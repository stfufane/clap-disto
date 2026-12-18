#pragma once

#include <initializer_list>
#include <visage/ui.h>

namespace stfefane::gui {

// Fades frames out when what they control has no effect (a filter switched off, the asymmetry with a
// drive type that ignores it). The frames stay usable. update() is called from the owner's draw().
class InactiveFade {
public:
    // Opacity of the frames when inactive.
    static constexpr float kInactiveAlpha = .25f;

    InactiveFade() {
        mAnimation.setSourceValue(1.f);
        mAnimation.setTargetValue(kInactiveAlpha);
    }

    // immediately: no animation, for the initial state.
    void setActive(bool active, bool immediately = false) { mAnimation.target(!active, immediately); }

    // Applies the current opacity to the frames, and keeps redrawing the owner while animating.
    // Returns how inactive it is, from 0 (active) to 1 (inactive), to fade other things along.
    float update(visage::Frame& owner, std::initializer_list<visage::Frame*> frames) {
        const float alpha = mAnimation.update();
        for (auto* frame : frames) {
            frame->setAlphaTransparency(alpha);
        }
        if (mAnimation.isAnimating()) {
            owner.redraw();
        }
        return (1.f - alpha) / (1.f - kInactiveAlpha);
    }

private:
    visage::Animation<float> mAnimation { visage::Animation<float>::kSlowTime, visage::Animation<float>::kEaseOut,
                                          visage::Animation<float>::kEaseOut };
};

} // namespace stfefane::gui
