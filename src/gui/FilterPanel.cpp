#include "FilterPanel.h"

#include "LcdStyle.h"
#include "disstortion.h"
#include "embedded/disto_fonts.h"
#include "embedded/disto_images.h"

#include <algorithm>
#include <cctype>

namespace stfefane::gui {

FilterPanel::FilterPanel(Disstortion& d, const std::string& name, clap_id on_off, clap_id freq, clap_id res, clap_id gain, clap_id type)
: visage::Frame(name)
, mTitle(name)
, mFont(lcd::kFontSize, resources::fonts::PressStart2P_ttf)
, mOnOff(d, on_off, resources::images::on_off_svg, lcd::kInk)
, mType(d, type)
, mCurve(d, type, freq, res)
, mFreq(d, freq, "freq", "hz")
, mRes(d, res, "res", "")
, mGain(d, gain, "gain", "db") {
    // Lower case, like the rest of the interface
    std::transform(mTitle.begin(), mTitle.end(), mTitle.begin(), [](unsigned char c) { return std::tolower(c); });

    addChild(mOnOff);
    addChild(mType);
    addChild(mCurve);
    addChild(mFreq);
    addChild(mRes);
    addChild(mGain);

    mType.setPaletteOverride(kPaletteOverride);

    auto* on_off_param = d.getParameter(on_off);
    mOnOffAttachment = std::make_unique<params::ParameterAttachment>(on_off_param, [this](params::Parameter*, double new_val) {
        mInactiveFade.setActive(new_val > 0.5);
        redraw();
    });

    // The listener is only called on changes: start from the current value (e.g. when the editor is reopened).
    mInactiveFade.setActive(on_off_param->getValue() > 0.5, true);
}

void FilterPanel::draw(visage::Canvas& canvas) {
    // Dim the content of the screen when the filter is off. The knobs stay usable (to set the filter up
    // before switching it on).
    const float inactive_amount = mInactiveFade.update(*this, {&mType, &mCurve, &mFreq, &mRes, &mGain});

    constexpr float kBezel = 3.f;
    canvas.setColor(lcd::kBezel);
    canvas.roundedRectangle(0.f, 0.f, width(), height(), 10.f);
    canvas.setColor(lcd::kScreen);
    canvas.roundedRectangle(kBezel, kBezel, width() - 2.f * kBezel, height() - 2.f * kBezel, 8.f);

    canvas.setColor(visage::Color(lcd::kInk).withAlpha(1.f - inactive_amount * (1.f - InactiveFade::kInactiveAlpha)));
    canvas.text(mTitle, mFont, visage::Font::kLeft, 32.f, 12.f, 90.f, 16.f);
}

void FilterPanel::resized() {
    const float w = width();
    mOnOff.setBounds(12.f, 12.f, 16.f, 16.f);
    mType.setBounds(w - 87.f, 10.f, 75.f, 20.f);
    mCurve.setBounds(12.f, 38.f, w - 24.f, 96.f);

    const float knob_w = (w - 24.f) / 3.f;
    for (int i = 0; auto* knob : {&mFreq, &mRes, &mGain}) {
        knob->setBounds(12.f + knob_w * static_cast<float>(i++), 142.f, knob_w, height() - 152.f);
    }
}

} // namespace stfefane::gui
