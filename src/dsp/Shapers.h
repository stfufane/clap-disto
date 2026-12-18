#pragma once

#include <algorithm>
#include <cmath>

namespace stfefane::dsp {

enum class DistortionType {
    CUBIC_SATURATION,
    TUBE_SATURATION,
    ASYMMETRIC_CLIP,
    FOLDBACK,
    BITCRUSHER,
    WAVE_SHAPER,
    TUBE_SCREAMER,
    FUZZ_FACE
};

static constexpr double kMaxDriveDb = 36.;

// Whether the asymmetry has an effect with this type (the UI dims the asymmetry knob otherwise).
constexpr bool usesAsymmetry(DistortionType type) {
    switch (type) {
    case DistortionType::CUBIC_SATURATION:
    case DistortionType::TUBE_SATURATION:
    case DistortionType::ASYMMETRIC_CLIP:
    case DistortionType::TUBE_SCREAMER:
    case DistortionType::FUZZ_FACE: return true;
    case DistortionType::FOLDBACK:
    case DistortionType::BITCRUSHER:
    case DistortionType::WAVE_SHAPER: return false;
    }
    return true;
}

/**
 * Memoryless distortion curves, as free functions so they can be used both by the audio processing
 * and to measure their gain (see GainCompensation).
 * `drive` is a linear gain, `asym` is in [-0.5, 0.5].
 *
 * For the asymmetric curves, the asymmetry shifts the operating point of the curve (like a biased
 * tube/transistor), which generates even harmonics. Subtracting f(bias) keeps silence at 0, the
 * remaining DC introduced by the signal is removed by the DC blocker.
 */
namespace shapers {

// Classic cubic soft clipper: 1.5x - 0.5x^3 on [-1, 1], +/-1 outside.
// Continuous, and its slope reaches 0 at +/-1 so there is no hard corner.
inline double cubicClip(double x) {
    x = std::clamp(x, -1.0, 1.0);
    return 1.5 * x - 0.5 * x * x * x;
}

inline double cubicSaturation(double input, double drive, double asym) {
    return cubicClip(input * drive + asym) - cubicClip(asym);
}

inline double tubeSaturation(double input, double drive, double asym) {
    // Normalize tanh drive to avoid level jumps: y = tanh(g*x) / tanh(g)
    constexpr double g = 0.7;
    constexpr double norm = 0.6043677771171636; // tanh(g)
    const double x = input * drive;
    return (std::tanh(g * (x + asym)) - std::tanh(g * asym)) / norm;
}

inline double asymmetricClip(double input, double drive, double asym) {
    const double x = input * drive;
    // Positive asymmetry raises the positive threshold and lowers the negative one (in absolute value).
    const double pos_thresh = 0.7 + asym * 0.3;
    const double neg_thresh = -0.7 + asym * 0.3;
    if (x > pos_thresh) {
        return pos_thresh + (x - pos_thresh) * 0.1;
    }
    if (x < neg_thresh) {
        return neg_thresh + (x - neg_thresh) * 0.1;
    }
    return x;
}

inline double foldback(double input, double drive) {
    const double x = input * drive;
    constexpr double threshold = 1.0;
    // Modulo-based foldback into [-threshold, threshold]
    double y = std::fmod(std::abs(x), 2.0 * threshold);
    if (y > threshold) {
        y = 2.0 * threshold - y;
    }
    return std::copysign(y, x) * 0.7; // Scale down to prevent excessive levels
}

inline double waveShaper(double input, double drive) {
    // Sigmoid-based waveshaping, getting harder with the drive
    const double x = input * drive;
    const double k = 2.0 * drive;
    return x * (1.0 + k) / (1.0 + k * std::abs(x));
}

inline double fuzz(double input, double drive, double asym) {
    // Fuzz Face-inspired germanium transistor distortion, with an asymmetric curve
    const double x = input * drive * 1.5;
    const double ax = std::abs(x);
    if (x >= 0.0) {
        return (1.0 - std::exp(-ax * (2.0 + asym))) * 0.8;
    }
    return -(1.0 - std::exp(-ax * (2.0 - asym))) * 0.8;
}

// Dispatch for the memoryless types. Bitcrusher and Tube Screamer have a state: they are handled by MultiDisto.
inline double shape(DistortionType type, double input, double drive, double asym) {
    switch (type) {
    case DistortionType::CUBIC_SATURATION: return cubicSaturation(input, drive, asym);
    case DistortionType::TUBE_SATURATION: return tubeSaturation(input, drive, asym);
    case DistortionType::ASYMMETRIC_CLIP: return asymmetricClip(input, drive, asym);
    case DistortionType::FOLDBACK: return foldback(input, drive);
    case DistortionType::WAVE_SHAPER: return waveShaper(input, drive);
    case DistortionType::FUZZ_FACE: return fuzz(input, drive, asym);
    case DistortionType::BITCRUSHER:
    case DistortionType::TUBE_SCREAMER: break;
    }
    return input;
}

} // namespace shapers
} // namespace stfefane::dsp
