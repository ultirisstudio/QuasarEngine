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
        /// The factor of the light of the sky. For a sky normalized by PanoramaSettings::Normalize, it is the strength
        /// of the sky next to a DirectionalLight of intensity 1, for example 0.25 for a clear day.
        float Intensity = 1.0f;
    };
}
