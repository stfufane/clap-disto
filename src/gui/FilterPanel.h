#pragma once

#include "FilterCurve.h"
#include "FilterSelector.h"
#include "InactiveFade.h"
#include "LcdKnob.h"
#include "ToggleButton.h"

#include <clap/id.h>
#include <visage/ui.h>

namespace stfefane::gui {

namespace stfefane {
class Disstortion;
}

// A filter as a retro LCD screen: on/off switch, title and type on top, the response curve, then the knobs.
class FilterPanel : public visage::Frame {
public:
    FilterPanel(Disstortion& d, const std::string& name, clap_id on_off, clap_id freq, clap_id res, clap_id gain, clap_id type);

    void draw(visage::Canvas& canvas) override;
    void resized() override;

    // Palette override of the type buttons, so they are drawn in the LCD colors.
    static inline const visage::theme::OverrideId kPaletteOverride { 2 };

private:
    std::string mTitle;
    visage::Font mFont;

    ToggleButton mOnOff;
    FilterSelector mType;
    FilterCurve mCurve;
    LcdKnob mFreq;
    LcdKnob mRes;
    LcdKnob mGain;

    // Fades the screen content when the filter is off (the switch stays fully visible).
    InactiveFade mInactiveFade;
    std::unique_ptr<params::ParameterAttachment> mOnOffAttachment;
};

}
