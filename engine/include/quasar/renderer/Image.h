#pragma once

/// \file
/// \brief Images: the pixels of a PNG, JPEG, BMP or TGA file, decoded in memory.
/// \author Kurogenshi
/// \date 2026-11-18

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace Quasar
{
    struct Image;

    /// @brief One channel of an image made by Image::CombineChannels(): the red channel of an image, or a value.
    struct ImageChannel
    {
        const Image* Source = nullptr; ///< The image whose red channel is copied, which is its gray for a grayscale image.
        std::uint8_t Value = 255;      ///< The value of every pixel when there is no Source.
    };

    /// @brief The pixels of a decoded image, ready to fill a Texture2D of format TextureFormat::Rgba8 or
    /// TextureFormat::Srgba8.
    ///
    /// Each pixel has 4 bytes, red, green, blue and alpha, and the rows go from the top of the image to its bottom, as
    /// in the file. An image without alpha is opaque, and a grayscale image has the same value in red, green and blue.
    struct Image
    {
        std::uint32_t Width = 0;       ///< The width, in pixels.
        std::uint32_t Height = 0;      ///< The height, in pixels.
        std::vector<std::byte> Pixels; ///< Width * Height * 4 bytes.

        /// @brief Decodes the image of a PNG, JPEG, BMP or TGA file.
        /// @return The image, or nothing if the file cannot be read or decoded. The reason is logged as an engine error.
        static std::optional<Image> FromFile(const std::filesystem::path& file);

        /// @brief Decodes the content of a PNG, JPEG, BMP or TGA file, already in memory.
        /// @return The image, or nothing if the data cannot be decoded. The reason is logged as an engine error.
        static std::optional<Image> FromMemory(std::span<const std::byte> encoded);

        /// @brief Makes an image whose red, green, blue and alpha channels each come from another image or are a
        /// value, for example to pack the occlusion, the roughness and the metalness of a material into one texture.
        /// @param channels The red, green, blue and alpha channels, in this order.
        /// @return The image, of the size of the sources, or nothing if no channel has a source or if the sources have
        /// different sizes. The reason is logged as an engine error.
        static std::optional<Image> CombineChannels(const std::array<ImageChannel, 4>& channels);

        /// @brief Encodes the image as a PNG file, for example a texture made from other images when a material is
        /// imported. The folders of the file must exist.
        /// @return True if the file was written. The reason of a failure is logged as an engine error.
        bool WritePng(const std::filesystem::path& file) const;
    };

    /// @brief The pixels of a decoded image of high dynamic range, such as the panorama of a sky in a Radiance `.hdr`
    /// file, ready to fill a Texture2D of format TextureFormat::Rgba16F.
    ///
    /// Each pixel has 4 floats, red, green, blue and alpha, in linear values that can go above 1, and the rows go from
    /// the top of the image to its bottom, as in the file.
    struct HdrImage
    {
        std::uint32_t Width = 0;   ///< The width, in pixels.
        std::uint32_t Height = 0;  ///< The height, in pixels.
        std::vector<float> Pixels; ///< Width * Height * 4 floats.

        /// @brief Decodes the image of a Radiance `.hdr` file. A PNG, JPEG, BMP or TGA file is also read, its sRGB
        /// colors converted to linear values from 0 to 1.
        /// @return The image, or nothing if the file cannot be read or decoded. The reason is logged as an engine error.
        static std::optional<HdrImage> FromFile(const std::filesystem::path& file);

        /// @brief Decodes the content of a file, already in memory, as FromFile() does.
        /// @return The image, or nothing if the data cannot be decoded. The reason is logged as an engine error.
        static std::optional<HdrImage> FromMemory(std::span<const std::byte> encoded);
    };
}
