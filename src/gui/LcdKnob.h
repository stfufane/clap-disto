#pragma once

#include "RotaryKnob.h"

#include <string>

namespace stfefane::gui {

// Knob for the retro LCD screens: a thin circle with a pointer, its label above and a compact value
// below. The mouse handling is the RotaryKnob one.
class LcdKnob final : public RotaryKnob {
public:
    LcdKnob(Disstortion& disstortion, clap_id param_id, std::string label, std::string unit);

    void draw(visage::Canvas& canvas) override;

private:
    std::string mLabel;
    std::string mUnit;
    visage::Font mLcdFont;
};

} // namespace stfefane::gui
