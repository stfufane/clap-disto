#include "PresetsPanel.h"

#include "disstortion.h"
#include "embedded/disto_images.h"
#include "embedded/disto_fonts.h"
#include "presets/PresetFormat.h"
#include "presets/PresetManager.h"

namespace stfefane::gui {

namespace {
// Menu ids: the presets use their index in the list, the actions are above.
constexpr int kInitId = 100000;
constexpr int kSaveId = 100001;
constexpr int kSaveAsId = 100002;
constexpr int kDeleteId = 100003;
constexpr int kOverwriteId = 100004;
constexpr int kCancelOverwriteId = 100005;
} // namespace

const std::string PresetsPanel::kPanelName = "Presets Panel";

PresetsPanel::PresetsPanel(const Disstortion& d)
: visage::Frame(kPanelName)
, presets::PresetManager::Listener(d.getPresetManager())
, mFont(14.f, resources::fonts::PressStart2P_ttf)
, mPrevButton(resources::images::prev_preset_svg.data, resources::images::prev_preset_svg.size)
, mNextButton(resources::images::next_preset_svg.data, resources::images::next_preset_svg.size)
, mSaveButton(resources::images::save_svg.data, resources::images::save_svg.size)
, mPresetName(mPresetManager.getCurrentPreset(), mFont) {

    addChild(mPrevButton);
    addChild(mNextButton);
    addChild(mSaveButton);
    addChild(mPresetName);
    addChild(mNameEditor, false);

    setPaletteOverride(visage::theme::OverrideId(1));

    mPrevButton.onMouseDown() = [this](const visage::MouseEvent&) { mPresetManager.loadPreset(presets::PresetLoad::ePrev); };
    mNextButton.onMouseDown() = [this](const visage::MouseEvent&) { mPresetManager.loadPreset(presets::PresetLoad::eNext); };
    mSaveButton.onMouseDown() = [this](const visage::MouseEvent&) { showNameEditor(defaultSaveName()); };
    mPresetName.onToggle() = [this](visage::Button*, bool) { showPresetMenu(); };

    mNameEditor.setFont(mFont);
    mNameEditor.setTextFieldEntry(); // single line, everything selected when focused
    mNameEditor.setMaxCharacters(64);
    mNameEditor.onEnterKey() = [this] { commitNameEditor(); };
    mNameEditor.onEscapeKey() = [this] { hideNameEditor(); };
    mNameEditor.onFocusLost = [this] { hideNameEditor(); };

    updatePresetName();
}

void PresetsPanel::currentPresetChanged(const std::string&, bool) {
    updatePresetName();
}

void PresetsPanel::updatePresetName() {
    auto text = mPresetManager.getCurrentPreset();
    if (mPresetManager.isModified()) {
        text += " *";
    }
    mPresetName.setText(text);
}

void PresetsPanel::showPresetMenu() {
    // The folder may have changed outside the plugin.
    mPresetManager.refreshPresetList();
    const auto& presets = mPresetManager.getPresetList();
    const auto& current = mPresetManager.getCurrentPreset();
    const bool is_file = mPresetManager.isCurrentPresetAFile();

    visage::PopupMenu menu;
    if (presets.empty()) {
        menu.addOption(-1, "No presets").enable(false);
    }
    for (size_t i = 0; i < presets.size(); ++i) {
        menu.addOption(static_cast<int>(i), presets[i]).select(presets[i] == current);
    }
    menu.addBreak();
    menu.addOption(kInitId, "Init");
    menu.addOption(kSaveId, "Save").enable(is_file && mPresetManager.isModified());
    menu.addOption(kSaveAsId, "Save as...");
    if (is_file) {
        // The confirmation is a sub menu: deleting needs two clicks.
        visage::PopupMenu delete_menu("Delete");
        delete_menu.addOption(kDeleteId, "Delete \"" + current + "\"");
        menu.addSubMenu(std::move(delete_menu));
    }

    menu.onSelection() = [this](int id) {
        const auto& list = mPresetManager.getPresetList();
        if (id >= 0 && static_cast<size_t>(id) < list.size()) {
            // Copy: loading a preset can rescan the list.
            const std::string preset_name = list[static_cast<size_t>(id)];
            mPresetManager.loadPreset(preset_name);
            return;
        }
        switch (id) {
        case kInitId: mPresetManager.resetPresetState(); break;
        case kSaveId: mPresetManager.savePreset(std::string(mPresetManager.getCurrentPreset())); break;
        case kSaveAsId: showNameEditor(defaultSaveName()); break;
        case kDeleteId: mPresetManager.deletePreset(std::string(mPresetManager.getCurrentPreset())); break;
        default: break;
        }
    };
    menu.show(&mPresetName);
}

std::string PresetsPanel::defaultSaveName() const {
    // Start from the current name, unless it's the default state.
    return mPresetManager.isCurrentPresetAFile() ? mPresetManager.getCurrentPreset() : std::string();
}

void PresetsPanel::showNameEditor(const std::string& initial_name) {
    mNameEditor.setText(initial_name);
    mNameEditor.setDefaultText("Preset name");
    mNameEditor.setVisible(true);
    mPresetName.setVisible(false);
    mNameEditor.requestKeyboardFocus();
}

void PresetsPanel::hideNameEditor() {
    if (!mNameEditor.isVisible()) {
        return;
    }
    mNameEditor.setVisible(false);
    mPresetName.setVisible(true);
}

void PresetsPanel::commitNameEditor() {
    const auto preset_name = presets::sanitizePresetName(mNameEditor.text().toUtf8());
    if (!preset_name) {
        // Stay in the editor, with a hint.
        mNameEditor.setText("");
        mNameEditor.setDefaultText("Invalid name");
        return;
    }
    hideNameEditor();
    if (mPresetManager.presetExists(*preset_name)) {
        confirmOverwrite(*preset_name);
    } else {
        mPresetManager.savePreset(*preset_name);
    }
}

void PresetsPanel::confirmOverwrite(const std::string& preset_name) {
    visage::PopupMenu menu;
    menu.addOption(kOverwriteId, "Overwrite \"" + preset_name + "\"");
    menu.addOption(kCancelOverwriteId, "Cancel");
    // Cancel goes back to the name editor to choose another name. Clicking outside the menu aborts the save.
    menu.onSelection() = [this, preset_name](int id) {
        if (id == kOverwriteId) {
            mPresetManager.savePreset(preset_name);
        } else if (id == kCancelOverwriteId) {
            showNameEditor(preset_name);
        }
    };
    menu.show(&mPresetName);
}

void PresetsPanel::resized() {
    mPrevButton.setBounds(10.f, 8.f, 32.f, 32.f);
    mNextButton.setBounds(48.f, 8.f, 32.f, 32.f);
    mPresetName.setBounds(92.f, 8.f, 300.f, 32.f);
    mNameEditor.setBounds(mPresetName.bounds());
    mSaveButton.setBounds(400.f, 8.f, 32.f, 32.f);
}

void PresetsPanel::draw(visage::Canvas& canvas) {
    // TODO: frame (re-export from Designer)
    canvas.setColor(0xffedae49);
    canvas.roundedRectangle(0.f, 0.f, width(), height(), 16.f);
}

} // namespace stfefane::gui
