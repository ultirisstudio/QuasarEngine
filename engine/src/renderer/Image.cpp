#include <quasar/renderer/Image.h>

#include <quasar/io/File.h>
#include <quasar/log/Log.h>

#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::size_t Channels = 4;

        template <typename Pixel>
        struct PixelsDeleter
        {
            void operator()(Pixel* pixels) const { stbi_image_free(pixels); }
        };

        bool CanDecode(std::span<const std::byte> encoded, const std::string& name)
        {
            if (encoded.empty())
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: the data is empty", name);
                return false;
            }
            if (encoded.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: it is larger than 2 GB", name);
                return false;
            }
            return true;
        }

        const stbi_uc* AsStbBytes(std::span<const std::byte> encoded)
        {
            // stb reads the bytes as unsigned characters, which hold the same values
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            return reinterpret_cast<const stbi_uc*>(encoded.data());
        }

        std::optional<Image> Decode(std::span<const std::byte> encoded, const std::string& name)
        {
            if (!CanDecode(encoded, name))
            {
                return std::nullopt;
            }

            int width = 0;
            int height = 0;
            int fileChannels = 0;
            const std::unique_ptr<stbi_uc, PixelsDeleter<stbi_uc>> pixels(
                stbi_load_from_memory(AsStbBytes(encoded), static_cast<int>(encoded.size()), &width, &height, &fileChannels, static_cast<int>(Channels)));
            if (pixels == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: {}", name, stbi_failure_reason());
                return std::nullopt;
            }

            Image image{.Width = static_cast<std::uint32_t>(width), .Height = static_cast<std::uint32_t>(height), .Pixels = {}};
            const std::size_t size = std::size_t{image.Width} * image.Height * Channels;
            const std::span<const std::byte> bytes = std::as_bytes(std::span<const stbi_uc>(pixels.get(), size));
            image.Pixels.assign(bytes.begin(), bytes.end());
            return image;
        }

        std::optional<HdrImage> DecodeHdr(std::span<const std::byte> encoded, const std::string& name)
        {
            if (!CanDecode(encoded, name))
            {
                return std::nullopt;
            }

            int width = 0;
            int height = 0;
            int fileChannels = 0;
            const std::unique_ptr<float, PixelsDeleter<float>> pixels(
                stbi_loadf_from_memory(AsStbBytes(encoded), static_cast<int>(encoded.size()), &width, &height, &fileChannels, static_cast<int>(Channels)));
            if (pixels == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: {}", name, stbi_failure_reason());
                return std::nullopt;
            }

            const std::size_t size = std::size_t{static_cast<std::uint32_t>(width)} * static_cast<std::uint32_t>(height) * Channels;
            const std::span<const float> values(pixels.get(), size);
            return HdrImage{.Width = static_cast<std::uint32_t>(width), .Height = static_cast<std::uint32_t>(height), .Pixels = {values.begin(), values.end()}};
        }
    }

    std::optional<Image> Image::FromFile(const std::filesystem::path& file)
    {
        const std::optional<std::vector<std::byte>> encoded = ReadBinaryFile(file);
        if (!encoded)
        {
            return std::nullopt;
        }
        return Decode(*encoded, "'" + file.generic_string() + "'");
    }

    std::optional<Image> Image::FromMemory(std::span<const std::byte> encoded)
    {
        return Decode(encoded, "in memory");
    }

    std::optional<HdrImage> HdrImage::FromFile(const std::filesystem::path& file)
    {
        const std::optional<std::vector<std::byte>> encoded = ReadBinaryFile(file);
        if (!encoded)
        {
            return std::nullopt;
        }
        return DecodeHdr(*encoded, "'" + file.generic_string() + "'");
    }

    std::optional<HdrImage> HdrImage::FromMemory(std::span<const std::byte> encoded)
    {
        return DecodeHdr(encoded, "in memory");
    }

    std::optional<Image> Image::CombineChannels(const std::array<ImageChannel, 4>& channels)
    {
        const auto hasSource = [](const ImageChannel& channel) { return channel.Source != nullptr; };
        if (std::ranges::none_of(channels, hasSource))
        {
            QUASAR_ENGINE_ERROR("Cannot combine the channels of images without any image");
            return std::nullopt;
        }
        const Image& size = *std::ranges::find_if(channels, hasSource)->Source;
        const std::size_t bytes = std::size_t{size.Width} * size.Height * Channels;
        for (const ImageChannel& channel : channels)
        {
            if (channel.Source == nullptr)
            {
                continue;
            }
            if (channel.Source->Width != size.Width || channel.Source->Height != size.Height)
            {
                QUASAR_ENGINE_ERROR("Cannot combine the channels of images of {}x{} and {}x{}: they must have the same size", size.Width, size.Height,
                                    channel.Source->Width, channel.Source->Height);
                return std::nullopt;
            }
            if (channel.Source->Pixels.size() != bytes)
            {
                QUASAR_ENGINE_ERROR("Cannot combine the channels of an image of {}x{} with {} bytes instead of {}", size.Width, size.Height,
                                    channel.Source->Pixels.size(), bytes);
                return std::nullopt;
            }
        }

        Image image{.Width = size.Width, .Height = size.Height, .Pixels = std::vector<std::byte>(bytes)};
        for (std::size_t channel = 0; channel < channels.size(); ++channel)
        {
            const ImageChannel& from = channels.at(channel);
            for (std::size_t pixel = channel; pixel < bytes; pixel += Channels)
            {
                image.Pixels[pixel] = from.Source != nullptr ? from.Source->Pixels[pixel - channel] : static_cast<std::byte>(from.Value);
            }
        }
        return image;
    }

    bool Image::WritePng(const std::filesystem::path& file) const
    {
        if (Width == 0 || Height == 0 || Pixels.size() != std::size_t{Width} * Height * Channels)
        {
            QUASAR_ENGINE_ERROR("Cannot write the PNG file '{}': the image of {}x{} pixels has {} bytes", file.generic_string(), Width, Height, Pixels.size());
            return false;
        }
        std::vector<std::byte> encoded;
        const auto append = [](void* context, void* data, int size)
        {
            auto* bytes = static_cast<std::vector<std::byte>*>(context);
            const std::span<const std::byte> written(static_cast<const std::byte*>(data), static_cast<std::size_t>(size));
            bytes->insert(bytes->end(), written.begin(), written.end());
        };
        const int stride = static_cast<int>(Width * Channels);
        if (stbi_write_png_to_func(append, &encoded, static_cast<int>(Width), static_cast<int>(Height), static_cast<int>(Channels), Pixels.data(), stride) == 0)
        {
            QUASAR_ENGINE_ERROR("Cannot encode the PNG file '{}'", file.generic_string());
            return false;
        }
        return WriteBinaryFile(file, encoded);
    }
}
