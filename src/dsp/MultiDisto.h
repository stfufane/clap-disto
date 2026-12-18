#pragma once

#include "OverSampler.h"
#include "Shapers.h"
#include "SmoothedValue.h"
#include "SvfFilter.h"
#include "TubeScreamer.h"
#include <clap/id.h>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace stfefane::params {
class Parameters;
}

namespace stfefane::dsp {

class MultiDisto {
public:
    MultiDisto() = default;

    // [main-thread] Keep a reference on the parameters to be able to denormalize values.
    void init(const params::Parameters& parameters);

    // [audio-thread, or main-thread while not active] Apply a new normalized parameter value.
    void setParameter(clap_id param_id, double value);

    void setSampleRate(double samplerate);
    void reset();

    double process(double input);

    static constexpr std::vector<std::string> types() {
        return {"Cubic Saturation", "Tube Saturation", "Asymmetric Clip", "Foldback",
                "Bitcrush",         "Waveshaper",      "Tube Screamer",   "Fuzz"};
    }

private:
    // DC blocking filter (one-pole high-pass)
    struct DCBlocker {
        double x1 = 0.0, y1 = 0.0;
        double R = 0.995; // pole location (close to 1 for DC blocking)

        // Keep the same cutoff whatever the sample rate.
        void setup(double sample_rate, double cutoff_hz = 20.) {
            R = std::exp(-2.0 * std::numbers::pi * cutoff_hz / sample_rate);
        }

        void reset() {
            x1 = 0.0;
            y1 = 0.0;
        }

        double process(double input) {
            const double output = input - x1 + R * y1;
            x1 = input;
            y1 = output;
            return output;
        }
    };

    void smoothValues();
    // Values derived from the drive and the type (drive in dB, TS settings, auto gain), only recomputed when they change.
    void updateDriveDependents();

    [[nodiscard]] double bitcrushDistortion(double input);

    double mSampleRate = 44100.0;
    DistortionType mType = DistortionType::TUBE_SCREAMER;

    SvfFilter mPreFilter;
    SvfFilter mPostFilter;
    DCBlocker mDCBlocker;
    Oversampler mOversampler;
    // The dry signal does the same oversampling round trip (without processing) so that it stays
    // phase-aligned with the wet one: otherwise mixing them would comb-filter the high end.
    Oversampler mDryOversampler;
    TubeScreamer mTubeScreamer;

    // State for bitcrusher sample-rate reduction
    int mBitcrushPhase = 0;
    double mBitcrushHold = 0.0;

    const params::Parameters* mParameters = nullptr;

    // Every continuous value is smoothed to avoid zipper noise and pops.
    SmoothedValue mInputGain;
    SmoothedValue mOutputGain;
    SmoothedValue mDrive;
    SmoothedValue mAsymmetry;        // For asymmetric distortion
    SmoothedValue mMix;              // Wet/dry mix
    SmoothedValue mPreFilterAmount;  // 0 = off, 1 = on: the filters always run and are crossfaded
    SmoothedValue mPostFilterAmount;
    SmoothedValue mAutoGain;         // Compensation gain for the current type/drive
    SmoothedValue mAutoGainAmount;   // 0 = off, 1 = on

    double mDriveDb = 0.;
    bool mDriveDependentsDirty = true;
};

} // namespace stfefane::dsp
