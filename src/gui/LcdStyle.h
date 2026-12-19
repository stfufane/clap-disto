#pragma once

// Shared look of the retro LCD screens (filter panels).
namespace stfefane::gui::lcd {

constexpr unsigned int kScreen = 0xff003d5b;  // Screen background
constexpr unsigned int kBezel = 0xff00798c;   // Screen border
constexpr unsigned int kInk = 0xffedae49;     // Lit pixels and text
constexpr unsigned int kInkDim = 0x40edae49;  // Unlit pixels, grid
constexpr float kPixel = 3.f;                 // Size of a screen "pixel"
constexpr float kFontSize = 8.f;              // PressStart2P is drawn for multiples of 8

} // namespace stfefane::gui::lcd
