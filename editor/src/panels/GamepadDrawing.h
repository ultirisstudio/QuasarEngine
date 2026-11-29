#pragma once

#include <quasar/input/GamepadState.h>

namespace Quasar::Editor
{
    inline constexpr float GamepadViewWidth = 480.0f;
    inline constexpr float GamepadViewSpacing = 40.0f;
    inline constexpr float GamepadDrawingWidth = (GamepadViewWidth * 2.0f) + GamepadViewSpacing;
    inline constexpr float GamepadDrawingHeight = 340.0f;

    void DrawGamepad(const GamepadState& state);
}
