#pragma once

/// \file
/// \brief ImGui widgets that change the settings of the window and of a SceneRenderer while the application runs.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Window.h>
#include <quasar/scene/SceneRenderer.h>

namespace Quasar
{
    /// @brief Draws, in the current ImGui window, the settings of the window and of a scene renderer, which apply at
    /// once, for example in a debug window of a game or in a panel of the editor.
    ///
    /// The settings are, in order: the fullscreen and the VSync of the window, the antialiasing, the shadows, the
    /// ambient occlusion, the fog volume and the visibility of the sky, the exposure and the tonemapping, and the
    /// post-processing effects, each with a checkbox and, for a Bloom, its settings. See SceneRendererSettings.
    /// @param window The window.
    /// @param renderer The scene renderer, or nullptr to draw only the settings of the window.
    void DrawGraphicsSettings(Window& window, SceneRenderer* renderer);
}
