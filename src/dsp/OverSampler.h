#pragma once

#include <array>
#include <cstddef>

namespace stfefane::dsp {

/**
 * Chain of first-order allpass sections, (c + z^-1) / (1 + c z^-1), running at the low rate.
 * Two of them, in parallel, form a polyphase IIR half-band filter.
 */
template <std::size_t N>
class AllpassChain {
public:
    explicit constexpr AllpassChain(const std::array<double, N>& coefs) : mCoefs(coefs) {}

    void reset() {
        mX1.fill(0.);
        mY1.fill(0.);
    }

    double process(double x) {
        for (std::size_t i = 0; i < N; ++i) {
            const double y = mCoefs[i] * (x - mY1[i]) + mX1[i];
            mX1[i] = x;
            mY1[i] = y;
            x = y;
        }
        return x;
    }

private:
    std::array<double, N> mCoefs;
    std::array<double, N> mX1{};
    std::array<double, N> mY1{};
};

/**
 * 2x up/down sampler using a polyphase IIR half-band filter: H(z) = 0.5 * (A0(z^2) + z^-1 A1(z^2)).
 * NB_COEFS coefficients alternate between the two allpass paths (even indices -> A0, odd -> A1).
 */
template <std::size_t NB_COEFS>
class HalfBandStage {
    static_assert(NB_COEFS % 2 == 0, "Coefficients are split between two paths");
    static constexpr std::size_t kPathSize = NB_COEFS / 2;

public:
    explicit constexpr HalfBandStage(const std::array<double, NB_COEFS>& coefs)
        : mPath0(split(coefs, 0)), mPath1(split(coefs, 1)) {}

    void reset() {
        mPath0.reset();
        mPath1.reset();
    }

    // One input sample -> two output samples (unity gain in the passband)
    void upsample(double x, double& out0, double& out1) {
        out0 = mPath0.process(x);
        out1 = mPath1.process(x);
    }

    // Two input samples (x0 is the oldest) -> one output sample
    double downsample(double x0, double x1) {
        return 0.5 * (mPath0.process(x1) + mPath1.process(x0));
    }

private:
    static constexpr std::array<double, kPathSize> split(const std::array<double, NB_COEFS>& coefs, std::size_t offset) {
        std::array<double, kPathSize> path{};
        for (std::size_t i = 0; i < kPathSize; ++i) {
            path[i] = coefs[i * 2 + offset];
        }
        return path;
    }

    AllpassChain<kPathSize> mPath0;
    AllpassChain<kPathSize> mPath1;
};

/**
 * 4x oversampler made of two cascaded 2x half-band stages.
 * The filters are minimum-phase IIRs: there is no latency to report, but there is a small phase shift,
 * so a dry signal mixed with the processed one should go through an identical Oversampler.
 */
class Oversampler {
public:
    static constexpr int FACTOR = 4;

    Oversampler();

    void reset();

    // Generate FACTOR oversampled samples for one input sample. They can be processed in place.
    std::array<double, FACTOR>& upsample(double input);
    // Bring the FACTOR (processed) oversampled samples back to the base rate.
    [[nodiscard]] double downsample();

private:
    using FirstStage = HalfBandStage<10>;  // base rate <-> 2x, steep: ~107 dB rejection, passband up to 0.2265 fs(2x)
    using SecondStage = HalfBandStage<4>;  // 2x <-> 4x, relaxed transition: ~79 dB rejection

    std::array<double, FACTOR> mBuffer = {};

    // Each direction needs its own filter states.
    FirstStage mUp1;
    SecondStage mUp2;
    SecondStage mDown2;
    FirstStage mDown1;
};

} // namespace stfefane::dsp
