#pragma once

#include "SmoothedValue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace stfefane::dsp {

/**
 * Linear trapezoidal state variable filter (Andrew Simper, Cytomic, "SvfLinearTrapOptimised2").
 *
 * Unlike a direct form biquad, its state stays meaningful when the coefficients change, so it can be
 * modulated quickly without pops. Every setting is smoothed internally:
 * - frequency in the log domain (so a sweep sounds even),
 * - Q and gain linearly,
 * - the output mixing coefficients (m0, m1, m2), so changing the filter type morphs instead of clicking.
 */
class SvfFilter {
public:
    enum class Type {
        LowPass,
        HighPass,
        BandPass, // constant skirt gain, peak gain = Q (same as the RBJ cookbook version)
        Notch,
        Peak,
        AllPass,
        LowShelf,
        HighShelf
    };

    static std::vector<std::string> types() {
        return {"LowPass", "HighPass", "BandPass", "Notch", "Peak", "AllPass", "LowShelf", "HighShelf"};
    }

    // The types exposed by the filter type parameters, in parameter order. The DSP supports all the types:
    // exposing another one is adding it here (and a button in FilterSelector).
    // The parameter index is saved in presets and automation: this list is append only.
    static constexpr std::array kParamTypes{Type::LowPass, Type::HighPass, Type::BandPass};

    static std::vector<std::string> paramTypeNames() {
        const auto names = types();
        std::vector<std::string> param_names;
        for (const auto type : kParamTypes) {
            param_names.push_back(names[static_cast<size_t>(type)]);
        }
        return param_names;
    }

    static Type typeFromParamIndex(double index) {
        const auto i = std::clamp<long>(std::lround(index), 0, static_cast<long>(kParamTypes.size()) - 1);
        return kParamTypes[static_cast<size_t>(i)];
    }

    void setSampleRate(double sample_rate, double smoothing_ms = 20.) {
        mSampleRate = sample_rate;
        mLogFreq.setup(sample_rate, smoothing_ms);
        mQ.setup(sample_rate, smoothing_ms);
        mGainDb.setup(sample_rate, smoothing_ms);
        for (auto& m : mM) {
            m.setup(sample_rate, smoothing_ms * .5);
        }
        updateCoefficients();
    }

    void setType(Type type) {
        mType = type;
        mDirty = true;
    }
    void setFreq(double freq) {
        mLogFreq = std::log(std::max(freq, 1.));
        mDirty = true;
    }
    void setQ(double q) {
        mQ = std::max(q, 1e-3);
        mDirty = true;
    }
    void setGainDb(double gain_db) {
        mGainDb = gain_db;
        mDirty = true;
    }

    // Clear the state and jump to the target settings.
    void reset() {
        mIc1eq = 0.;
        mIc2eq = 0.;
        mLogFreq.snap();
        mQ.snap();
        mGainDb.snap();
        updateCoefficients();
        for (auto& m : mM) {
            m.snap();
        }
    }

    double process(double v0) {
        // Only recompute the coefficients while something is moving.
        // Every smoother must advance, so no short-circuit evaluation here.
        bool params_moving = mLogFreq.process();
        params_moving = mQ.process() || params_moving;
        params_moving = mGainDb.process() || params_moving;
        if (params_moving || mDirty) {
            updateCoefficients();
            mDirty = false;
        }
        for (auto& m : mM) {
            m.process();
        }

        const double v3 = v0 - mIc2eq;
        const double v1 = mA1 * mIc1eq + mA2 * v3;
        const double v2 = mIc2eq + mA2 * mIc1eq + mA3 * v3;
        mIc1eq = 2. * v1 - mIc1eq;
        mIc2eq = 2. * v2 - mIc2eq;

        return mM[0] * v0 + mM[1] * v1 + mM[2] * v2;
    }

private:
    void updateCoefficients() {
        // Keep the cutoff safely below Nyquist, tan() goes to infinity at fs/2.
        const double freq = std::min(std::exp(static_cast<double>(mLogFreq)), mSampleRate * 0.49);
        const double q = mQ;
        const double a = std::pow(10., mGainDb / 40.);

        double g = std::tan(std::numbers::pi * freq / mSampleRate);
        double k = 1. / q;
        double m0 = 0., m1 = 0., m2 = 0.;

        switch (mType) {
        case Type::LowPass: m2 = 1.; break;
        case Type::HighPass: m0 = 1.; m1 = -k; m2 = -1.; break;
        case Type::BandPass: m1 = 1.; break;
        case Type::Notch: m0 = 1.; m1 = -k; break;
        case Type::AllPass: m0 = 1.; m1 = -2. * k; break;
        case Type::Peak:
            k = 1. / (q * a);
            m0 = 1.; m1 = k * (a * a - 1.);
            break;
        case Type::LowShelf:
            g /= std::sqrt(a);
            m0 = 1.; m1 = k * (a - 1.); m2 = a * a - 1.;
            break;
        case Type::HighShelf:
            g *= std::sqrt(a);
            m0 = a * a; m1 = k * (1. - a) * a; m2 = 1. - a * a;
            break;
        }

        mA1 = 1. / (1. + g * (g + k));
        mA2 = g * mA1;
        mA3 = g * mA2;
        mM[0] = m0;
        mM[1] = m1;
        mM[2] = m2;
    }

    Type mType = Type::LowPass;
    double mSampleRate = 44100.;

    SmoothedValue mLogFreq;
    SmoothedValue mQ;
    SmoothedValue mGainDb;
    bool mDirty = true;

    // Coefficients
    double mA1 = 0., mA2 = 0., mA3 = 0.;
    std::array<SmoothedValue, 3> mM; // output mix of v0 (input), v1 (band) and v2 (low)

    // State
    double mIc1eq = 0., mIc2eq = 0.;
};

} // namespace stfefane::dsp
