#pragma once

#include "gui/IParamControl.h"
#include "visage_widgets/button.h"

#include <embedded_file.h>

namespace stfefane {
class Disstortion;
}

namespace stfefane::gui {


class ToggleButton final : public IParamControl {
public:
    // `icon` is drawn with `on_color` when on, red when off: it must use fills only.
    ToggleButton(Disstortion& disstortion, clap_id param_id, const visage::EmbeddedFile& icon,
                 unsigned int on_color = 0xffffffff);

    void mouseDown(const visage::MouseEvent& e) override;
    void mouseEnter(const visage::MouseEvent& e) override;
    void mouseExit(const visage::MouseEvent& e) override;

protected:
    void draw(visage::Canvas& canvas) override;

private:
    visage::EmbeddedFile mIcon;
    unsigned int mOnColor;
};

}
