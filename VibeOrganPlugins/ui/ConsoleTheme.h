#pragma once
#include "IControls.h"

namespace organ::ui::theme {
using namespace iplug;
// A single achromatic palette shared by all controls.
inline igraphics::IColor gray(int level, int alpha = 255) {
    return {alpha, level, level, level};
}
inline const auto background = gray(17);
inline const auto surface = gray(30);
inline const auto recess = gray(12);
inline const auto button = gray(42);
inline const auto hover = gray(62);
inline const auto border = gray(110);
inline const auto text = gray(240);
inline const auto muted = gray(181);
inline const auto selected = gray(221);
inline const auto darkText = gray(20);
inline const auto disabledText = gray(130);
inline const auto keyWhite = gray(235);
inline const auto keyBlack = gray(25);
inline const auto keyWhiteDown = gray(124);
inline const auto keyBlackDown = gray(180);

inline igraphics::IVStyle sliderStyle() {
    using namespace igraphics;
    return DEFAULT_STYLE.WithColor(kBG, background)
        .WithColor(kFG, selected)
        .WithColor(kPR, text)
        .WithColor(kFR, border)
        .WithColor(kHL, gray(255, 40))
        .WithColor(kSH, recess)
        .WithColor(kX1, muted)
        .WithColor(kX2, muted)
        .WithColor(kX3, muted)
        .WithDrawShadows(false)
        .WithHideCursor(false)
        .WithLabelText(IText(14.f, text, "OrganFont", EAlign::Center, EVAlign::Top))
        .WithValueText(IText(13.f, text, "OrganFont", EAlign::Center, EVAlign::Bottom));
}
}
