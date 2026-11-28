#pragma once

/// \file
/// \brief Environment maps: the light that surrounds a scene, such as a sky, in a cube texture.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>

#include <cstdint>
#include <filesystem>

namespace Quasar
{
    /// @brief Makes the cube texture of a panorama in equirectangular projection, such as the HDR image of a sky.
    ///
    /// The width of the panorama makes a full turn around +Y, and its height goes from straight up at its top to straight
    /// down at its bottom. Its center is in the direction -Z, with +X on its right, so that a camera looking along -Z
    /// sees it upright and not mirrored. A compute shader of the engine resources writes the faces, then the mipmaps are
    /// computed.
    /// @param context The context that creates the texture.
    /// @param panorama The panorama, read with its filter at its full size, for example of format TextureFormat::Rgba16F
    /// and with the wrapping TextureWrap::Repeat so that its left and right edges meet.
    /// @param size The size of the faces, in pixels. A quarter of the width of the panorama keeps about all its detail.
    /// @return The cube texture, of format TextureFormat::Rgba16F with mipmaps, or nullptr if the shader cannot be read
    /// or created, or if the texture cannot be created. The reason is logged as an engine error.
    [[nodiscard]] Scope<TextureCube> CreateEnvironmentMap(GraphicsContext& context, Texture2D& panorama, std::uint32_t size);

    /// @brief Reads a panorama from an image file, usually a Radiance `.hdr` file, and makes its cube texture with
    /// CreateEnvironmentMap(). See HdrImage::FromFile().
    /// @return The cube texture, or nullptr if the file cannot be read or the texture cannot be made. The reason is
    /// logged as an engine error.
    [[nodiscard]] Scope<TextureCube> LoadEnvironmentMap(GraphicsContext& context, const std::filesystem::path& file, std::uint32_t size = 1024);
}
