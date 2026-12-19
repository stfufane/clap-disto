#include "DisstortionEditor.h"

#include "disstortion.h"
#include "dsp/Shapers.h"
#include "embedded/disto_images.h"
#include "embedded/disto_shaders.h"
#include "gui/LcdStyle.h"
#include "params/Parameters.h"
#include "utils/Logger.h"

namespace stfefane::gui {

using namespace visage::dimension;

DisstortionEditor::DisstortionEditor(Disstortion& d)
: mDisstortion(d)
, mPresetsPanel(d)
, mInputGain(d, params::eInGain)
, mGainLink(d, params::eGainLink, resources::images::link_svg, 0xffedae49)
, mOutputGain(d, params::eOutGain)
, mDrive(d, params::eDrive)
, mAsymmetry(d, params::eAsymmetry)
, mMix(d, params::eMix)
, mDriveSelector(d, params::eDriveType)
, mPreFilter(d, "Pre Filter", params::ePreFilterOn, params::ePreFilterFreq, params::ePreFilterQ, params::ePreFilterGain, params::ePreFilterType)
, mPostFilter(d, "Post Filter", params::ePostFilterOn, params::ePostFilterFreq, params::ePostFilterQ, params::ePostFilterGain, params::ePostFilterType)
{
    LOG_INFO("ui", "[DisstortionEditor::createUI]");

    addChild(mPresetsPanel);
    addChild(mInputGain);
    addChild(mGainLink);
    addChild(mOutputGain);
    addChild(mDrive);
    addChild(mAsymmetry);
    addChild(mMix);
    addChild(mDriveSelector);

    addChild(mPreFilter);
    addChild(mPostFilter);

    mPalette.initWithDefaults();
    setPalette(&mPalette);

    mPalette.setColor(visage::ToggleButton::ToggleButtonOn, 0xffedae49);
    mPalette.setColor(visage::ToggleButton::ToggleButtonOnHover, 0xffedae49);
    mPalette.setColor(visage::ToggleButton::ToggleButtonOff, 0xffa55555);
    mPalette.setColor(visage::ToggleButton::ToggleButtonOffHover, 0xffedae49);

    mPalette.setColor(visage::UiButton::UiButtonBackground, 0xffedae49);
    mPalette.setColor(visage::UiButton::UiButtonBackgroundHover, 0xdfedae49);
    mPalette.setColor(visage::UiButton::UiButtonText, 0xff003d5b);
    mPalette.setColor(visage::UiButton::UiButtonTextHover, 0xff00798c);

    // Filter type buttons, on the LCD screens: lit when selected, dim otherwise.
    const auto filter_palette = FilterPanel::kPaletteOverride;
    mPalette.setColor(filter_palette, visage::ToggleButton::ToggleButtonOn, lcd::kInk);
    mPalette.setColor(filter_palette, visage::ToggleButton::ToggleButtonOnHover, lcd::kInk);
    mPalette.setColor(filter_palette, visage::ToggleButton::ToggleButtonOff, 0x60edae49);
    mPalette.setColor(filter_palette, visage::ToggleButton::ToggleButtonOffHover, 0xc0edae49);

    mPalette.setColor(mPresetsPanelPalette, visage::ToggleButton::ToggleButtonOn, 0xff003d5b);
    mPalette.setColor(mPresetsPanelPalette, visage::ToggleButton::ToggleButtonOnHover, 0xff00798c);
    // Preset arrows and save icons: same colors as the preset name, dark blue and teal on hover.
    mPalette.setColor(mPresetsPanelPalette, visage::ToggleButton::ToggleButtonOff, 0xff003d5b);
    mPalette.setColor(mPresetsPanelPalette, visage::ToggleButton::ToggleButtonOffHover, 0xff00798c);

    // visage doesn't export the popup menu theme ids in a header: they are found by name.
    // The popups don't inherit the presets panel override, they use these global colors.
    const auto popup_colors = visage::theme::ColorId::nameIdMap();
    const auto popup_values = visage::theme::ValueId::nameIdMap();
    const auto set_popup_color = [&](const std::string& name, unsigned int color) {
        if (const auto it = popup_colors.find(name); it != popup_colors.end()) {
            mPalette.setColor(it->second, color);
        }
    };
    set_popup_color("PopupMenuBackground", 0xffedae49);
    set_popup_color("PopupMenuBorder", 0xff003d5b);
    set_popup_color("PopupMenuText", 0xff003d5b);
    set_popup_color("PopupMenuDisabledText", 0x80003d5b);
    set_popup_color("PopupMenuSelection", 0xff00798c);
    set_popup_color("PopupMenuSelectionText", 0xffedae49);
    if (const auto it = popup_values.find("PopupFontSize"); it != popup_values.end()) {
        mPalette.setValue(it->second, 14.f);
    }

    mDrive.setFontSize(42.f);

    mGlitchShader = std::make_unique<visage::ShaderPostEffect>(resources::shaders::vs_custom,
                                                               resources::shaders::fs_glitch);
    mDrive.setPostEffect(mGlitchShader.get());

    // Make the glitch effect react to the level of drive (0 = no glitch).
    const auto update_glitch_amount = [this](params::Parameter* param, double new_val) {
        const auto linear_gain = utils::dbToLinear(param->getValueType().denormalizedValue(new_val));
        if (utils::almostEqual(linear_gain, 1.)) {
            mGlitchShader->setUniformValue("u_glitch_amount", 0.f);
        } else {
            mGlitchShader->setUniformValue("u_glitch_amount", static_cast<float>(linear_gain) / 15.f);
        }
    };

    auto* drive_param = d.getParameter(params::eDrive);
    mDriveAttachment = std::make_unique<params::ParameterAttachment>(drive_param, update_glitch_amount);
    // The listener is only called on changes: initialize the uniform with the current value.
    update_glitch_amount(drive_param, drive_param->getValue());

    // Dim the asymmetry knob when the drive type ignores it (it stays usable).
    const auto uses_asymmetry = [](double drive_type) {
        return dsp::usesAsymmetry(static_cast<dsp::DistortionType>(std::lround(drive_type)));
    };
    auto* drive_type_param = d.getParameter(params::eDriveType);
    mDriveTypeAttachment = std::make_unique<params::ParameterAttachment>(drive_type_param, [this, uses_asymmetry](params::Parameter*, double new_val) {
        mAsymmetryFade.setActive(uses_asymmetry(new_val));
        redraw();
    });
    mAsymmetryFade.setActive(uses_asymmetry(drive_type_param->getValue()), true);
}

void DisstortionEditor::draw(visage::Canvas& canvas) {
    mAsymmetryFade.update(*this, {&mAsymmetry});

    canvas.setColor(0xffffffff);
    canvas.fill(0, 0, width(), height());
    canvas.image(resources::images::disstortion_png.data, resources::images::disstortion_png.size, 0.f, 0.f, width(), height());
}

void DisstortionEditor::resized() {
    ApplicationWindow::resized();

    mPresetsPanel.setBounds(80.f, 16.f, 440.f, 48.f);

    mInputGain.setBounds(40.f, 80.f, 78.f, 78.f);
    mGainLink.setBounds(124.f, 109.f, 20.f, 20.f);
    mOutputGain.setBounds(472.f, 80.f, 78.f, 78.f);
    mDrive.setBounds(194.f, 80.f, 212.f, 212.f);
    mAsymmetry.setBounds(270.f, 440.f, 60.f, 60.f);
    mMix.setBounds(270.f, 545.f, 60.f, 60.f);
    mDriveSelector.setBounds(0.f, 345.7f, width(), 64.f);

    mPreFilter.setBounds(6.f, 412.f, 214.f, 230.f);
    mPostFilter.setBounds(380.f, 412.f, 214.f, 230.f);
}

int DisstortionEditor::pluginWidth() const {
#if __APPLE__
    return width();
#else
    return nativeWidth();
#endif
}

int DisstortionEditor::pluginHeight() const {
#if __APPLE__
    return height();
#else
    return nativeHeight();
#endif
}

void DisstortionEditor::setPluginDimensions(int width, int height) {
#if __APPLE__
    setWindowDimensions(width, height);
#else
    setNativeWindowDimensions(width, height);
#endif
}

} // namespace stfefane::gui
