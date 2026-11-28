#pragma once

/// \file
/// \brief The sky of a scene, drawn behind its meshes.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/renderer/Texture.h>

namespace Quasar
{
    /// @brief The sky of a scene: an environment map drawn in every direction where no mesh is seen, instead of the
    /// background color.
    ///
    /// The sky turns with the rotation of its entity in the world, for example around +Y to bring the sun of the image
    /// where the scene needs it. The SceneRenderer draws the first one it finds that has a map. See LoadEnvironmentMap().
    struct SkyboxComponent
    {
        TextureCube* Map = nullptr; ///< The environment map, which must stay alive while the component uses it.
        float Intensity = 1.0f;     ///< The factor of the light of the sky, which an HDR sky can need above or below 1.
    };
}
