#include "LcdKnob.h"

#include "LcdStyle.h"
#include "embedded/disto_fonts.h"
#include "params/Parameter.h"

#include <cmath>
#include <cstdio>
#include <numbers>

namespace stfefane::gui {

namespace {
// Fits the narrow LCD columns: 1.2k, 440, 12.5, 0.71
std::string compactValue(double v) {
    char buf[16];
    const double a = std::abs(v);
    if (a >= 1000.) {
        std::snprintf(buf, sizeof(buf), "%.1fk", v / 1000.);
    } else if (a >= 100.) {
        std::snprintf(buf, sizeof(buf), "%.0f", v);
    } else if (a >= 10.) {
        std::snprintf(buf, sizeof(buf), "%.1f", v);
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f", v);
    }
    return buf;
}
} // namespace

LcdKnob::LcdKnob(Disstortion& disstortion, clap_id param_id, std::string label, std::string unit)
: RotaryKnob(disstortion, param_id)
, mLabel(std::move(label))
, mUnit(std::move(unit))
, mLcdFont(lcd::kFontSize, resources::fonts::PressStart2P_ttf) {
}

void LcdKnob::draw(visage::Canvas& canvas) {
    const float w = width();
    const float h = height();
    constexpr float kTextHeight = 10.f;
    constexpr float kTextGap = 5.f;

    canvas.setColor(lcd::kInk);
    canvas.text(mLabel, mLcdFont, visage::Font::kCenter, 0.f, 0.f, w, kTextHeight);
    const double value = mParam->getValueType().denormalizedValue(mCurrentValue.load(std::memory_order_relaxed));
    canvas.text(compactValue(value) + mUnit, mLcdFont, visage::Font::kCenter, 0.f, h - kTextHeight, w, kTextHeight);

    // A thin circle with a pointer. The pointer covers 270 degrees, the gap at the bottom.
    const float ring_size = std::min(w, h - 2.f * (kTextHeight + kTextGap)) - 6.f;
    const float cx = w * .5f;
    const float cy = h * .5f;
    const float radius = ring_size * .5f;
    constexpr float kThickness = 2.f;
    canvas.setColor(lcd::kInk);
    canvas.ring(cx - radius, cy - radius, ring_size, kThickness);

    constexpr float kStart = .75f * std::numbers::pi_v<float>;
    constexpr float kSweep = 1.5f * std::numbers::pi_v<float>;
    const float angle = kStart + kSweep * static_cast<float>(getNormalizedCurrentValue());
    const float dx = std::cos(angle);
    const float dy = std::sin(angle);
    canvas.segment(cx + dx * radius * .25f, cy + dy * radius * .25f, cx + dx * (radius - 2.f * kThickness),
                   cy + dy * (radius - 2.f * kThickness), kThickness, false);
}

} // namespace stfefane::gui
