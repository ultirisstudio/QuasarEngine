#pragma once

/// \file
/// \brief Prepares the HDR panorama of a sky before it becomes an Environment.
/// \author Kurogenshi
/// \date 2026-11-29

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>

namespace Quasar
{
    struct HdrImage;

    /// @brief How the panorama of a sky becomes an environment. See Environment::Load().
    struct PanoramaSettings
    {
        std::uint32_t Size = 1024; ///< The size of the faces of the sky, in pixels.

        /// How many times brighter than the median of the upper half of the sky a pixel must be to belong to its sun. The
        /// sun is lowered to this brightness, and its light is given back as a PanoramaSun, so that a DirectionalLight
        /// can give it with shadows. 0 keeps the sun in the sky.
        float SunThreshold = 50.0f;

        /// Scales the sky so that its light makes a white matte surface facing up as bright as a DirectionalLight of
        /// intensity 1 straight above it, whatever the brightness of the file. The intensity of the sky, see
        /// SkyboxComponent::Intensity, is then its strength next to such a light: 0.2 lights the surface as a fifth of
        /// it. The sun taken out is scaled the same.
        bool Normalize = true;

        /// @brief Compares the settings one by one.
        bool operator==(const PanoramaSettings&) const = default;
    };

    /// @brief The sun of a panorama, as a DirectionalLight would give its light.
    struct PanoramaSun
    {
        glm::vec3 Direction{0.0f, 1.0f, 0.0f}; ///< The direction toward the sun, in the space of the panorama.
        glm::vec3 Color{1.0f};                 ///< The color of its light, whose largest channel is 1.

        /// The intensity of a DirectionalLight of this color that lights a surface as the sun of the panorama did.
        float Intensity = 0.0f;
    };

    /// The largest value of a texture of format TextureFormat::Rgba16F, which holds the panoramas and the skies.
    inline constexpr float MaxPanoramaValue = 65504.0f;

    /// @brief Prepares the pixels of a panorama to fill a texture of format TextureFormat::Rgba16F, and takes its sun
    /// out.
    ///
    /// The values that are not numbers or are negative become 0, and the values above MaxPanoramaValue are lowered to
    /// it, as the graphics card would make them infinite or leave them undefined, which would spread through the
    /// mipmaps and the light of the sky.
    ///
    /// The sun is the pixels above PanoramaSettings::SunThreshold around the brightest pixel, within a few degrees. Its
    /// light would reach every surface without shadows through the light of the sky, so it is lowered to the
    /// threshold and given back to be drawn by a DirectionalLight. The other bright pixels, such as lamps, are kept.
    /// Then the sky is normalized, see PanoramaSettings::Normalize. A sky without light from above is not, with an
    /// engine warning.
    /// @param image The panorama in equirectangular projection, as Environment::FromPanorama() reads it, changed in
    /// place.
    /// @param settings How the panorama becomes an environment.
    /// @return The sun, or nothing if no pixel is above the threshold or if the threshold is 0.
    std::optional<PanoramaSun> PreparePanorama(HdrImage& image, const PanoramaSettings& settings);
}
