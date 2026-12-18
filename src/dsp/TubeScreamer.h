#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace stfefane::dsp {

/**
 * First-order TPT (topology preserving transform) filter: low-pass and high-pass outputs.
 * Stable and click-free when its cutoff is modulated.
 */
class OnePole {
public:
    void setCutoff(double freq, double sample_rate) {
        freq = std::clamp(freq, 1., sample_rate * 0.45);
        const double g = std::tan(std::numbers::pi * freq / sample_rate);
        mG = g / (1. + g);
    }
    void reset() { mState = 0.; }

    double lowPass(double x) {
        const double v = (x - mState) * mG;
        const double lp = v + mState;
        mState = lp + v;
        return lp;
    }
    double highPass(double x) { return x - lowPass(x); }

private:
    double mG = 0.;
    double mState = 0.;
};

/**
 * Tube Screamer (TS808) inspired overdrive, modeled after the structure of the circuit:
 *
 * - Clipping stage: a non-inverting op-amp whose gain only applies above ~720 Hz (4.7k + 0.047uF to
 *   ground), with two antiparallel diodes in the feedback loop. The output is the clean input plus the
 *   clipped, amplified part: y = x + diodes(gain * HP720(x)). The bass is never clipped, which gives
 *   the characteristic tight low end and mid hump.
 *   The 51pF capacitor in the feedback loop low-passes the amplified part, lower when the drive goes up.
 * - Tone stage: approximated with a one-pole low-pass (tone knob around noon).
 *
 * The clipping stage runs in the oversampled domain, the tone stage at the base rate.
 */
class TubeScreamer {
public:
    void setSampleRates(double base_rate, double oversampled_rate) {
        mOversampledRate = oversampled_rate;
        mHighPass.setCutoff(kGainStageHighPassHz, oversampled_rate);
        mTone.setCutoff(kToneLowPassHz, base_rate);
        setDrive(mKnob);
    }

    // Drive knob position in [0, 1]
    void setDrive(double knob) {
        mKnob = std::clamp(knob, 0., 1.);
        // The drive pot is an audio (log) taper: ~10% of its resistance at mid course.
        const double r_drive = kDrivePot * (std::pow(10., 2. * mKnob) - 1.) / 99.;
        const double r_feedback = kFeedbackResistor + r_drive;
        // Non-inverting gain minus the unity part, which goes through unclipped.
        mGain = r_feedback / kGroundResistor;
        mFeedbackLowPass.setCutoff(1. / (2. * std::numbers::pi * r_feedback * kFeedbackCap), mOversampledRate);
    }

    // Asymmetry in [-0.5, 0.5]: mismatched diodes, the knees move apart.
    void setAsymmetry(double asym) {
        mPosKnee = kDiodeKnee * (1. + asym);
        mNegKnee = kDiodeKnee * (1. - asym);
    }

    void reset() {
        mHighPass.reset();
        mFeedbackLowPass.reset();
        mTone.reset();
    }

    // Clipping stage, at the oversampled rate
    double processClipping(double x) {
        const double amplified = mGain * mFeedbackLowPass.lowPass(mHighPass.highPass(x));
        return x + diodes(amplified);
    }

    // Tone stage, at the base rate
    double processTone(double x) { return mTone.lowPass(x); }

private:
    // Smooth, bounded approximation of a diode pair in the feedback loop: linear for small signals,
    // then saturating at the knee voltage. The exponent sets how sharp the knee is.
    double diodes(double v) const {
        const double knee = v >= 0. ? mPosKnee : mNegKnee;
        constexpr double n = 2.5;
        return v / std::pow(1. + std::pow(std::abs(v) / knee, n), 1. / n);
    }

    // Circuit values (TS808)
    static constexpr double kGroundResistor = 4.7e3;
    static constexpr double kFeedbackResistor = 51e3;
    static constexpr double kDrivePot = 500e3;
    static constexpr double kFeedbackCap = 51e-12;
    static constexpr double kGainStageHighPassHz = 720.; // 1 / (2 pi 4.7k 0.047uF)
    static constexpr double kToneLowPassHz = 3200.;
    static constexpr double kDiodeKnee = 0.6;             // full scale ~ 1V, silicon diodes ~0.6V

    double mOversampledRate = 4 * 44100.;
    double mKnob = 0.5;
    double mGain = 1.;
    double mPosKnee = kDiodeKnee;
    double mNegKnee = kDiodeKnee;

    OnePole mHighPass;
    OnePole mFeedbackLowPass;
    OnePole mTone;
};

} // namespace stfefane::dsp
