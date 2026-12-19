#include "FilterCurve.h"

#include "LcdStyle.h"

#include "disstortion.h"
#include "dsp/SvfFilter.h"

#include <cmath>

namespace stfefane::gui {

namespace {
using lcd::kPixel;
constexpr unsigned int kFillColor = 0x90edae49; // Dithered, a plain transparent fill looks muddy on the blue
constexpr double kMinFreq = 20.;
constexpr double kMaxFreq = 20000.;
constexpr double kMinDb = -30.;
constexpr double kMaxDb = 24.; // Peaks above (resonance > ~16) are cut at the top of the screen

// Magnitude of the analog prototypes of SvfFilter (w = freq / cutoff).
// shortcut: only the types exposed by the parameters are drawn, the others draw flat: add them here when exposed.
double magnitudeDb(dsp::SvfFilter::Type type, double w, double q) {
    const double den = std::hypot(1. - w * w, w / q);
    double mag = 1.;
    switch (type) {
    case dsp::SvfFilter::Type::LowPass: mag = 1. / den; break;
    case dsp::SvfFilter::Type::HighPass: mag = w * w / den; break;
    case dsp::SvfFilter::Type::BandPass: mag = w / den; break;
    default: break;
    }
    return 20. * std::log10(std::max(mag, 1e-6));
}
} // namespace

FilterCurve::FilterCurve(Disstortion& d, clap_id type, clap_id freq, clap_id res)
: mType(d.getParameter(type))
, mFreq(d.getParameter(freq))
, mRes(d.getParameter(res)) {
    for (auto* param : {mType, mFreq, mRes}) {
        mAttachments.push_back(std::make_unique<params::ParameterAttachment>(param, [this](params::Parameter*, double) { redraw(); }));
    }
}

void FilterCurve::draw(visage::Canvas& canvas) {
    const float w = width();
    const float h = height();
    // Drawing area, in whole screen pixels (the screen itself is drawn by the panel)
    const int cols = static_cast<int>(w / kPixel);
    const int rows = static_cast<int>(h / kPixel);
    const float x0 = (w - cols * kPixel) * .5f;
    const float y0 = (h - rows * kPixel) * .5f;
    const auto row_of_db = [&](double db) {
        const double pos = (kMaxDb - std::clamp(db, kMinDb, kMaxDb)) / (kMaxDb - kMinDb);
        return std::min(static_cast<int>(pos * rows), rows - 1);
    };
    const auto col_of_freq = [&](double f) {
        return static_cast<int>(std::log(f / kMinFreq) / std::log(kMaxFreq / kMinFreq) * (cols - 1) + .5);
    };

    // Dotted grid: 0 dB, 100 Hz, 1 kHz and 10 kHz
    canvas.setColor(lcd::kInkDim);
    const int zero_row = row_of_db(0.);
    for (int c = 0; c < cols; c += 2) {
        canvas.rectangle(x0 + c * kPixel, y0 + zero_row * kPixel, kPixel, kPixel);
    }
    for (const double f : {100., 1000., 10000.}) {
        const int c = col_of_freq(f);
        for (int r = 0; r < rows; r += 2) {
            canvas.rectangle(x0 + c * kPixel, y0 + r * kPixel, kPixel, kPixel);
        }
    }

    const auto type = dsp::SvfFilter::typeFromParamIndex(mType->getValue());
    const double cutoff = mFreq->getValueType().denormalizedValue(mFreq->getValue());
    const double q = mRes->getValueType().denormalizedValue(mRes->getValue());

    int previous_row = -1;
    for (int c = 0; c < cols; ++c) {
        const double f = kMinFreq * std::pow(kMaxFreq / kMinFreq, static_cast<double>(c) / (cols - 1));
        const int row = row_of_db(magnitudeDb(type, f / cutoff, q));
        const float x = x0 + c * kPixel;

        // Area under the curve, checkerboard dithered
        canvas.setColor(kFillColor);
        for (int r = row + 1; r < rows; ++r) {
            if ((c + r) % 2 == 0) {
                canvas.rectangle(x, y0 + r * kPixel, kPixel, kPixel);
            }
        }

        // The curve, joined vertically to the previous column so steep slopes stay continuous
        const int top = previous_row < 0 ? row : std::min(row, previous_row + (row > previous_row ? 1 : 0));
        const int bottom = previous_row < 0 ? row : std::max(row, previous_row - (row < previous_row ? 1 : 0));
        canvas.setColor(lcd::kInk);
        canvas.rectangle(x, y0 + top * kPixel, kPixel, (bottom - top + 1) * kPixel);
        previous_row = row;
    }
}

} // namespace stfefane::gui
