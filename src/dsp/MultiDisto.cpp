#include "MultiDisto.h"

#include "GainCompensation.h"
#include "params/Parameters.h"
#include "utils/Logger.h"
#include "utils/Utils.h"
#include <algorithm>
#include <cmath>

namespace stfefane::dsp {

void MultiDisto::init(const params::Parameters& parameters) {
    mParameters = &parameters;
    // Build the auto gain table now, on the main thread, rather than on the first audio callback.
    (void)GainCompensation::get();
}

void MultiDisto::setParameter(clap_id param_id, double value) {
    using namespace params;
    const auto* param = mParameters ? mParameters->getParamById(param_id) : nullptr;
    if (param == nullptr) {
        return;
    }
    const auto denormalized = [&] { return param->getValueType().denormalizedValue(value); };

    switch (param_id) {
    case eAsymmetry: mAsymmetry = denormalized(); break;
    case eDrive: mDrive = utils::dbToLinear(denormalized()); break;
    case eInGain: mInputGain = utils::dbToLinear(denormalized()); break;
    case eOutGain: mOutputGain = utils::dbToLinear(denormalized()); break;
    case eMix: mMix = value; break;
    case eAutoGain: mAutoGainAmount = value > .5 ? 1. : 0.; break;
    case eDriveType:
        mType = static_cast<DistortionType>(std::lround(value));
        mDriveDependentsDirty = true;
        break;

    // Filter type indices match SvfFilter::types()
    case ePreFilterOn: mPreFilterAmount = value > .5 ? 1. : 0.; break;
    case ePreFilterType: mPreFilter.setType(static_cast<SvfFilter::Type>(std::lround(value))); break;
    case ePreFilterFreq: mPreFilter.setFreq(denormalized()); break;
    case ePreFilterQ: mPreFilter.setQ(denormalized()); break;
    case ePreFilterGain: mPreFilter.setGainDb(denormalized()); break;

    case ePostFilterOn: mPostFilterAmount = value > .5 ? 1. : 0.; break;
    case ePostFilterType: mPostFilter.setType(static_cast<SvfFilter::Type>(std::lround(value))); break;
    case ePostFilterFreq: mPostFilter.setFreq(denormalized()); break;
    case ePostFilterQ: mPostFilter.setQ(denormalized()); break;
    case ePostFilterGain: mPostFilter.setGainDb(denormalized()); break;

    default: break;
    }
}

void MultiDisto::setSampleRate(double samplerate) {
    LOG_INFO("dsp", "[MultiDisto::setSampleRate] new_samplerate = {}", samplerate);
    mSampleRate = samplerate;
    mPreFilter.setSampleRate(samplerate);
    mPostFilter.setSampleRate(samplerate);
    mDCBlocker.setup(samplerate);
    mTubeScreamer.setSampleRates(samplerate, samplerate * Oversampler::FACTOR);

    mInputGain.setup(samplerate, 20.);
    mOutputGain.setup(samplerate, 20.);
    mDrive.setup(samplerate, 10.);
    mAsymmetry.setup(samplerate, 5.);
    mMix.setup(samplerate, 20.);
    mPreFilterAmount.setup(samplerate, 10.);
    mPostFilterAmount.setup(samplerate, 10.);
    mAutoGain.setup(samplerate, 10.);
    mAutoGainAmount.setup(samplerate, 20.);
}

void MultiDisto::reset() {
    mPreFilter.reset();
    mPostFilter.reset();
    mDCBlocker.reset();
    mOversampler.reset();
    mDryOversampler.reset();
    mTubeScreamer.reset();
    mBitcrushPhase = 0;
    mBitcrushHold = 0.;
    // Jump directly to the target values, there's nothing to smooth from after a reset.
    for (auto* value : {&mInputGain, &mOutputGain, &mDrive, &mAsymmetry, &mMix, &mPreFilterAmount, &mPostFilterAmount,
                        &mAutoGainAmount}) {
        value->snap();
    }
    updateDriveDependents();
    mAutoGain.snap();
}

double MultiDisto::process(double input) {
    smoothValues();
    if (mDriveDependentsDirty) {
        updateDriveDependents();
    }

    // Dry signal for the mix, going through the same oversampling filters as the wet one (phase alignment).
    mDryOversampler.upsample(input);
    const double dry_signal = mDryOversampler.downsample();

    // Apply input gain
    double signal = input * mInputGain;

    // Pre-filter: always running (its state stays valid), crossfaded in/out when toggled.
    const double pre_filtered = mPreFilter.process(signal);
    signal += mPreFilterAmount * (pre_filtered - signal);

    // The non-linear stage always runs, even at 0 dB of drive: bypassing it when drive/asymmetry are
    // neutral used to cause a jump in the signal (and stale filter states) when leaving that position.
    auto& upsampled = mOversampler.upsample(signal);
    switch (mType) {
    case DistortionType::TUBE_SCREAMER:
        mTubeScreamer.setAsymmetry(mAsymmetry);
        for (auto& sample : upsampled) {
            sample = mTubeScreamer.processClipping(sample);
        }
        break;
    case DistortionType::BITCRUSHER:
        // Processed at the base rate below
        break;
    default:
        for (auto& sample : upsampled) {
            sample = shapers::shape(mType, sample, mDrive, mAsymmetry);
        }
        break;
    }
    signal = mOversampler.downsample();

    if (mType == DistortionType::TUBE_SCREAMER) {
        signal = mTubeScreamer.processTone(signal);
    } else if (mType == DistortionType::BITCRUSHER) {
        // Aliasing is part of the bitcrusher sound: run it at the base rate. The oversampler round trip
        // above keeps the same phase response as the other types.
        signal = bitcrushDistortion(signal);
    }

    signal = mDCBlocker.process(signal);

    // Auto gain: bring the wet signal back to the level of its input
    signal *= 1. + mAutoGainAmount * (mAutoGain - 1.);

    // Post-filter, same as the pre-filter
    const double post_filtered = mPostFilter.process(signal);
    signal += mPostFilterAmount * (post_filtered - signal);

    // Apply output gain
    signal *= mOutputGain;

    // Wet/dry mix
    signal = mMix * signal + (1.0 - mMix) * dry_signal;

    // Safety ceiling only (~+12 dBFS), transparent in normal use: it is there to protect ears and
    // speakers from e.g. a high-Q filter resonance, not to color the sound.
    constexpr double kSafetyCeiling = 4.0;
    return std::clamp(signal, -kSafetyCeiling, kSafetyCeiling);
}

void MultiDisto::smoothValues() {
    mInputGain.process();
    mOutputGain.process();
    if (mDrive.process()) {
        mDriveDependentsDirty = true;
    }
    mAsymmetry.process();
    mMix.process();
    mPreFilterAmount.process();
    mPostFilterAmount.process();
    mAutoGain.process();
    mAutoGainAmount.process();
}

void MultiDisto::updateDriveDependents() {
    mDriveDb = std::clamp(utils::linearToDB(mDrive), 0., kMaxDriveDb);
    mTubeScreamer.setDrive(mDriveDb / kMaxDriveDb);
    mAutoGain = GainCompensation::get().gain(mType, mDriveDb);
    mDriveDependentsDirty = false;
}

double MultiDisto::bitcrushDistortion(double input) {
    // Map drive (in dB) to a 0..1 control for bit depth and rate reduction
    const double drive_norm = mDriveDb / kMaxDriveDb;

    // Bit depth: from 16 bits (low drive) down to 4 bits (high drive)
    const int bits = std::clamp(4 + static_cast<int>(std::round((1.0 - drive_norm) * 12.0)), 1, 24);
    const double levels = std::pow(2.0, bits) - 1.0;

    // Sample-rate reduction: hold every N samples, from 1 (no SRR) up to ~40 at max drive
    const int hold_n = 1 + static_cast<int>(std::round(drive_norm * 39.0));

    // Quantize a clipped version of the signal to avoid explosive outputs
    const double x = std::clamp(input, -1.0, 1.0);

    if (mBitcrushPhase == 0) {
        mBitcrushHold = std::round(x * levels) / levels;
    }
    mBitcrushPhase = (mBitcrushPhase + 1) % hold_n;

    return mBitcrushHold;
}

} // namespace stfefane::dsp
