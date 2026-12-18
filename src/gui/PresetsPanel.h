#pragma once

#include "presets/PresetManager.h"

#include <functional>
#include <visage/ui.h>
#include <visage/widgets.h>

namespace stfefane {
class Disstortion;
} // namespace stfefane

namespace stfefane::gui {

class PresetsPanel : public visage::Frame, public presets::PresetManager::Listener {
public:
    explicit PresetsPanel(const Disstortion& d);

    void currentPresetChanged(const std::string& preset_name, bool modified) override;
    void resized() override;
    void draw(visage::Canvas& canvas) override;

    static const std::string kPanelName;

private:
    // Text editor that reports when it loses the keyboard focus (click outside), to close it.
    class NameEditor : public visage::TextEditor {
    public:
        using visage::TextEditor::TextEditor;
        void focusChanged(bool is_focused, bool was_clicked) override {
            visage::TextEditor::focusChanged(is_focused, was_clicked);
            if (!is_focused && onFocusLost) {
                onFocusLost();
            }
        }
        std::function<void()> onFocusLost;
    };

    void updatePresetName();
    void showPresetMenu();
    [[nodiscard]] std::string defaultSaveName() const;
    void showNameEditor(const std::string& initial_name);
    void hideNameEditor();
    void commitNameEditor();
    void confirmOverwrite(const std::string& preset_name);

    visage::Font mFont;

    visage::IconButton mPrevButton;
    visage::IconButton mNextButton;
    visage::IconButton mSaveButton;

    visage::UiButton mPresetName;
    NameEditor mNameEditor;
};

} // namespace stfefane::gui
