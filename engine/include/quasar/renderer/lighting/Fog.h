#pragma once

/// \file
/// \brief The fog of a scene, thick near the ground and thinner higher up.
/// \author Kurogenshi
/// \date 2026-11-30

#include <glm/vec3.hpp>

namespace Quasar
{
    /// @brief A fog whose density falls with the height, as the mist of a valley, which hides what is far away behind
    /// the light that it scatters.
    ///
    /// Above its height, the density falls by the factor e at each 1 / Falloff of height, and below it grows the same
    /// way. Each pixel is hidden by the fog that the view crosses to reach it, computed exactly for this density, so the
    /// fog costs the same whatever its size. The fog scatters the ambient light of the scene, the average of the sky or
    /// the ambient of the directional light, with a glow toward the directional light. It ignores the shadows.
    struct HeightFog
    {
        glm::vec3 Color{1.0f};      ///< The color that the fog gives to the light it scatters, in sRGB as in a color picker.
        float Density = 0.02f;      ///< The share of the light that the fog stops per unit of distance, at its height.
        float Height = 0.0f;        ///< The height of the density Density, in the world.
        float Falloff = 0.2f;       ///< How fast the density falls with the height. 0 gives the same density everywhere.
        float MaxOpacity = 1.0f;    ///< The most that the fog hides, from 0 to 1, so that far things stay a little seen.
        float SunScattering = 0.5f; ///< The strength of the glow of the fog toward the directional light.
    };
}
