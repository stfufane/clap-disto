#pragma once

#include <algorithm>
#include <cmath>

namespace stfefane::dsp {

/**
 * Tiny wrapper around a double value to avoid jumps when updating it (one-pole smoothing).
 */
struct SmoothedValue {
    double mSampleRate = 44100.0;
    double mCoeff = 0.0;
    double mProcessedValue = 0.0;
    double mTargetValue = 0.0;
    bool mSmoothing = false;

    void setup(double sr, double ms) {
        mSampleRate = sr;
        const double tau = std::max(1e-6, ms * 1e-3);
        mCoeff = 1.0 - std::exp(-1.0 / (tau * mSampleRate));
    }

    // Advance by one sample. Returns true while the value is still moving.
    bool process() {
        if (!mSmoothing) {
            return false;
        }
        mProcessedValue += mCoeff * (mTargetValue - mProcessedValue);
        // The one-pole never reaches its target exactly: snap when close enough (relative tolerance).
        if (std::abs(mTargetValue - mProcessedValue) <= 1e-7 * std::max(1.0, std::abs(mTargetValue))) {
            snap();
        }
        return true;
    }

    // Jump to the target value without smoothing
    void snap() {
        mProcessedValue = mTargetValue;
        mSmoothing = false;
    }

    [[nodiscard]] bool isSmoothing() const { return mSmoothing; }
    [[nodiscard]] double target() const { return mTargetValue; }

    // Allows to use arithmetic operations with a regular double.
    // Voluntarily not made explicit to allow simple automatic conversion.
    operator double() const {
        return mProcessedValue;
    }

    // Set the target with a simple value assignment
    SmoothedValue& operator=(double v) {
        mTargetValue = v;
        mSmoothing = mTargetValue != mProcessedValue;
        return *this;
    }
};

}
