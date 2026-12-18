#include "GainCompensation.h"

#include "TubeScreamer.h"
#include "utils/Utils.h"

#include <cmath>
#include <numbers>

namespace stfefane::dsp {

namespace {
constexpr double kReferenceAmplitude = 0.25; // -12 dBFS peak
constexpr double kMinGainDb = -30.;
constexpr double kMaxGainDb = 12.;

// RMS of the signal with its DC removed (asymmetric curves produce some, the DC blocker removes it).
template <typename Container>
double acRms(const Container& samples) {
    double mean = 0.;
    for (const auto s : samples) {
        mean += s;
    }
    mean /= static_cast<double>(samples.size());
    double sum = 0.;
    for (const auto s : samples) {
        sum += (s - mean) * (s - mean);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

// Memoryless curves: one period of a sine, sampled finely enough to capture its harmonics.
double measureShaper(DistortionType type, double drive) {
    constexpr int kSamples = 512;
    std::array<double, kSamples> out{};
    for (int i = 0; i < kSamples; ++i) {
        const double x = kReferenceAmplitude * std::sin(2. * std::numbers::pi * i / kSamples);
        out[i] = shapers::shape(type, x, drive, 0.);
    }
    return acRms(out);
}

// The Tube Screamer is frequency dependent: measured with a 1 kHz sine once its filters have settled.
double measureTubeScreamer(double drive_db) {
    constexpr double kRate = 192000.;
    constexpr double kFreq = 1000.;
    constexpr int kSettle = 4800;
    constexpr int kMeasure = 1920; // 10 periods
    TubeScreamer ts;
    ts.setSampleRates(kRate, kRate);
    ts.setDrive(drive_db / kMaxDriveDb);
    ts.reset();
    std::array<double, kMeasure> out{};
    for (int i = 0; i < kSettle + kMeasure; ++i) {
        const double x = kReferenceAmplitude * std::sin(2. * std::numbers::pi * kFreq * i / kRate);
        const double y = ts.processTone(ts.processClipping(x));
        if (i >= kSettle) {
            out[i - kSettle] = y;
        }
    }
    return acRms(out);
}
} // namespace

const GainCompensation& GainCompensation::get() {
    static const GainCompensation instance;
    return instance;
}

GainCompensation::GainCompensation() {
    const double reference_rms = kReferenceAmplitude / std::numbers::sqrt2;
    for (int t = 0; t < kNbTypes; ++t) {
        const auto type = static_cast<DistortionType>(t);
        for (int i = 0; i < kNbPoints; ++i) {
            const double drive_db = i * kStepDb;
            double rms = reference_rms;
            if (type == DistortionType::TUBE_SCREAMER) {
                rms = measureTubeScreamer(drive_db);
            } else if (type != DistortionType::BITCRUSHER) {
                rms = measureShaper(type, utils::dbToLinear(drive_db));
            }
            const double gain_db = utils::linearToDB(reference_rms / std::max(rms, 1e-9));
            mTable[t][i] = utils::dbToLinear(std::clamp(gain_db, kMinGainDb, kMaxGainDb));
        }
    }
}

double GainCompensation::gain(DistortionType type, double drive_db) const {
    const auto& row = mTable[static_cast<int>(type)];
    const double pos = std::clamp(drive_db / kStepDb, 0., static_cast<double>(kNbPoints - 1));
    const int index = std::min(static_cast<int>(pos), kNbPoints - 2);
    const double frac = pos - index;
    return row[index] + frac * (row[index + 1] - row[index]);
}

} // namespace stfefane::dsp
