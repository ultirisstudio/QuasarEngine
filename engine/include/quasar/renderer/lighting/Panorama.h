#pragma once

/// \file
/// \brief Prepares the HDR panorama of a sky before it becomes an Environment.
/// \author Kurogenshi
/// \date 2026-11-29

#include <cstdint>

namespace Quasar
{
    struct HdrImage;

    /// @brief How the panorama of a sky becomes an environment. See Environment::Load().
    struct PanoramaSettings
    {
        std::uint32_t Size = 1024; ///< The size of the faces of the sky, in pixels.

        /// @brief Compares the settings one by one.
        bool operator==(const PanoramaSettings&) const = default;
    };

    /// The largest value of a texture of format TextureFormat::Rgba16F, which holds the panoramas and the skies.
    inline constexpr float MaxPanoramaValue = 65504.0f;

    /// @brief Prepares the pixels of a panorama to fill a texture of format TextureFormat::Rgba16F.
    ///
    /// The values that are not numbers or are negative become 0, and the values above MaxPanoramaValue are lowered to
    /// it, as the graphics card would make them infinite or leave them undefined, which would spread through the
    /// mipmaps and the light of the sky.
    /// @param image The panorama, changed in place.
    void PreparePanorama(HdrImage& image);
}
