#pragma once

#include "FilterSelector.h"
#include "RotaryKnob.h"
#include "ToggleButton.h"

#include <clap/id.h>
#include <visage/ui.h>

namespace stfefane::gui {

namespace stfefane {
class Disstortion;
}

class FilterPanel : public visage::Frame {
public:
    FilterPanel(Disstortion& d, const std::string& name, clap_id on_off, clap_id freq, clap_id res, clap_id gain, clap_id type);

    void draw(visage::Canvas& canvas) override;
    void resized() override;

private:
    ToggleButton mOnOff;
    RotaryKnob mFreq;
    RotaryKnob mRes;
    RotaryKnob mGain;
    FilterSelector mType;

    // Opacity of the knobs and the type selector when the filter is off.
    static constexpr float kInactiveAlpha = .25f;

    bool mIsPre = true;
    bool mIsOn = true;
    // Fades the content in/out when the filter is switched on/off (value = content opacity).
    visage::Animation<float> mActiveAnimation { visage::Animation<float>::kSlowTime, visage::Animation<float>::kEaseOut,
                                                visage::Animation<float>::kEaseOut };
    std::unique_ptr<params::ParameterAttachment> mOnOffAttachment;
};

}
