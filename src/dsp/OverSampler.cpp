#include "OverSampler.h"

namespace stfefane::dsp {

namespace {
// Polyphase IIR half-band coefficients, designed with Laurent de Soras' method (HIIR library):
// - first stage: 10 coefficients, transition bandwidth 0.0235 (normalized to the 2x rate), ~107 dB stopband.
//   At 44.1 kHz the passband is flat up to 20 kHz.
// - second stage: 4 coefficients, transition bandwidth 0.13, ~79 dB stopband. It only has to reject
//   the images above the first stage's band, so it can be much cheaper.
constexpr std::array<double, 10> kFirstStageCoefs = {
    0.03538420336903475, 0.13213735417384895, 0.26704932710511725, 0.4139446882674383, 0.5527076490771554,
    0.6725698811238451,  0.7708279625160535,  0.8499267193408958,  0.9149404622386913, 0.9721451192598121};

constexpr std::array<double, 4> kSecondStageCoefs = {
    0.06701349064582354, 0.2468767582326931, 0.49912912667634296, 0.8095984263834161};
} // namespace

Oversampler::Oversampler()
: mUp1(kFirstStageCoefs)
, mUp2(kSecondStageCoefs)
, mDown2(kSecondStageCoefs)
, mDown1(kFirstStageCoefs) {}

void Oversampler::reset() {
    mBuffer.fill(0.);
    mUp1.reset();
    mUp2.reset();
    mDown2.reset();
    mDown1.reset();
}

std::array<double, Oversampler::FACTOR>& Oversampler::upsample(double input) {
    double a = 0., b = 0.;
    mUp1.upsample(input, a, b);
    mUp2.upsample(a, mBuffer[0], mBuffer[1]);
    mUp2.upsample(b, mBuffer[2], mBuffer[3]);
    return mBuffer;
}

double Oversampler::downsample() {
    const double a = mDown2.downsample(mBuffer[0], mBuffer[1]);
    const double b = mDown2.downsample(mBuffer[2], mBuffer[3]);
    return mDown1.downsample(a, b);
}

} // namespace stfefane::dsp
