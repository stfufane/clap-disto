#pragma once

#include "params/IParameterListener.h"

#include <clap/id.h>
#include <memory>
#include <vector>
#include <visage/ui.h>

namespace stfefane {
class Disstortion;
}

namespace stfefane::gui {

// Draws, on the LCD screen of a filter panel, the frequency response of a filter (type, frequency and resonance)
// with chunky pixels.
class FilterCurve : public visage::Frame {
public:
    FilterCurve(Disstortion& d, clap_id type, clap_id freq, clap_id res);

    void draw(visage::Canvas& canvas) override;

private:
    params::Parameter* mType;
    params::Parameter* mFreq;
    params::Parameter* mRes;
    std::vector<std::unique_ptr<params::ParameterAttachment>> mAttachments;
};

} // namespace stfefane::gui
