#include "DriveSelector.h"

#include "embedded/disto_fonts.h"
#include "embedded/disto_images.h"

#include <cmath>

namespace stfefane::gui {

DriveSelector::DriveSelector(Disstortion& d, clap_id param_id)
: IParamControl(d, param_id)
, mFont(20.f, resources::fonts::PressStart2P_ttf)
, mPrevButton(resources::images::prev_type_svg.data, resources::images::prev_type_svg.size)
, mNextButton(resources::images::next_type_svg.data, resources::images::next_type_svg.size) {
    addChild(mPrevButton);
    addChild(mNextButton);

    mPrevButton.onMouseDown() = [&](const visage::MouseEvent&) { updateValue(-1.); };
    mNextButton.onMouseDown() = [&](const visage::MouseEvent&) { updateValue(1.); };
}

void DriveSelector::draw(visage::Canvas& canvas) {
    const auto w = width();
    const auto h = height();

    canvas.setColor(0xffedae49);
    canvas.text(getValueString(), mFont, visage::Font::kCenter, 0, 0, w, h / 2.f);
}

void DriveSelector::resized() {
    const auto half_h = height() / 2.f;
    const auto half_w = width() / 2.f;
    constexpr auto button_margin = 12.f;
    constexpr auto button_width = 44.f;
    constexpr auto button_height = 41.f;

    mPrevButton.setBounds(half_w - button_margin - button_width, half_h, button_width, button_height);
    mNextButton.setBounds(half_w + button_margin, half_h, button_width, button_height);
}

void DriveSelector::updateValue(double increment) {
    const auto nb_steps = static_cast<long>(nbSteps());
    const auto current_type = std::lround(mCurrentValue.load(std::memory_order_relaxed));
    // Proper modulo for negative values (C++ % keeps the sign of the dividend), so prev wraps to the last type.
    const auto new_val = ((current_type + std::lround(increment)) % nb_steps + nb_steps) % nb_steps;
    beginChangeGesture();
    performChange(static_cast<double>(new_val));
    endChangeGesture();
}

} // namespace stfefane::gui
