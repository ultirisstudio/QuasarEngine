#pragma once

/// \file
/// \brief The fog of a scene, thick near the ground and thinner higher up.
/// \author Kurogenshi
/// \date 2026-11-30

#include <glm/vec3.hpp>

namespace Quasar
{
    /// The number of cells of the volume of fog across, up and in depth, which follow the view of the camera, as the
    /// Renderer computes it when HeightFog::VolumeDistance is above 0.
    inline constexpr glm::uvec3 FogVolumeSize{160, 90, 64};

    /// @brief Settings of the volume of the fog of a SceneRenderer. See HeightFog::VolumeDistance.
    struct FogVolumeSettings
    {
        bool Enabled = true;    ///< Whether the fog is computed in a volume, with the shafts of the shadows and the lights.
        float Distance = 64.0f; ///< The distance along the view up to which the fog is a volume.
    };

    /// @brief A fog whose density falls with the height, as the mist of a valley, which hides what is far away behind
    /// the light that it scatters.
    ///
    /// Above its height, the density falls by the factor e at each 1 / Falloff of height, and below it grows the same
    /// way. The fog scatters the directional light, more toward the direction of the light with a higher Anisotropy, and
    /// the ambient light of the scene: the ambient of the directional light, or the sky blurred as the reflections of the
    /// roughest surfaces, in the direction of the view. So the fog takes the colors of the sky around it, and below the
    /// horizon the colors of the ground of the sky, which it meets at the horizon without a seam.
    ///
    /// Without a volume, each pixel is hidden by the fog that the view crosses to reach it, computed exactly for this
    /// density, so the fog costs the same whatever its size, but it ignores the shadows and the point and spot lights.
    /// Up to VolumeDistance, the Renderer instead computes the fog in FogVolumeSize cells that follow the view, lit by
    /// the directional light through its shadows, which draws its shafts, and by the point and spot lights. Beyond
    /// VolumeDistance, the fog is computed exactly as without a volume.
    struct HeightFog
    {
        glm::vec3 Color{1.0f};      ///< The color that the fog gives to the light it scatters, in sRGB as in a color picker.
        float Density = 0.02f;      ///< The share of the light that the fog stops per unit of distance, at its height.
        float Height = 0.0f;        ///< The height of the density Density, in the world.
        float Falloff = 0.2f;       ///< How fast the density falls with the height. 0 gives the same density everywhere.
        float MaxOpacity = 1.0f;    ///< The most that the fog hides, from 0 to 1, so that far things stay a little seen.
        float SunScattering = 0.5f; ///< The share of the directional light that the fog scatters.
        /// How much more the fog scatters the light forward than back, from -0.9 to 0.9: 0 scatters it the same way in
        /// every direction, and 0.6 makes a bright glow around the directional light, as a real mist does.
        float Anisotropy = 0.6f;
        float VolumeDistance = 0.0f; ///< The distance along the view up to which the fog is a volume. 0 computes no volume.

        /// @brief Compares all the settings.
        bool operator==(const HeightFog&) const = default;
    };
}
