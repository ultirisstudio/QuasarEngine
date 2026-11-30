#pragma once

/// \file
/// \brief The fog of a scene, thick near the ground and thinner higher up.
/// \author Kurogenshi
/// \date 2026-11-30

#include <glm/vec3.hpp>

namespace Quasar
{
    /// @brief The fog of a scene, whose density falls with the height. See HeightFog.
    ///
    /// The fog has its density Density at the height of its entity in the world, so moving the entity up or down moves
    /// the fog. The SceneRenderer uses the first one it finds, and hides both the meshes and the sky behind it.
    struct FogComponent
    {
        glm::vec3 Color{1.0f};      ///< The color that the fog gives to the light it scatters, in sRGB as in a color picker.
        float Density = 0.02f;      ///< The share of the light that the fog stops per unit of distance, at the height of its entity.
        float Falloff = 0.2f;       ///< How fast the density falls with the height. 0 gives the same density everywhere.
        float MaxOpacity = 1.0f;    ///< The most that the fog hides, from 0 to 1, so that far things stay a little seen.
        float SunScattering = 0.5f; ///< The strength of the glow of the fog toward the directional light.
    };
}
