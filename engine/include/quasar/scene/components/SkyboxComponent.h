#pragma once

/// \file
/// \brief The sky of a scene, drawn behind its meshes and lighting them.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/asset/AssetHandle.h>
#include <quasar/renderer/lighting/Environment.h>

namespace Quasar
{
    /// @brief The sky of a scene: an environment drawn in every direction where no mesh is seen, instead of the
    /// background color, and whose light reaches the meshes from every direction.
    ///
    /// The sky turns with the rotation of its entity in the world, for example around +Y to bring the sun of the image
    /// where the scene needs it. The SceneRenderer uses the first one whose map its AssetManager gives, which replaces
    /// the ambient of the directional light. See AssetManager::ImportEnvironment().
    struct SkyboxComponent
    {
        AssetHandle<Environment> Map{}; ///< The environment.
        float Intensity = 1.0f;         ///< The factor of the light of the sky, which an HDR sky can need above or below 1.
    };
}
