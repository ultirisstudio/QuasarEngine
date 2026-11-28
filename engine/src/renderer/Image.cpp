#include <quasar/renderer/Image.h>

#include <quasar/io/File.h>
#include <quasar/log/Log.h>

#include <stb_image.h>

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

        struct PixelsDeleter
        {
            void operator()(stbi_uc* pixels) const { stbi_image_free(pixels); }
        };

        std::optional<Image> Decode(std::span<const std::byte> encoded, const std::string& name)
        {
            if (encoded.empty())
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: the data is empty", name);
                return std::nullopt;
            }
            if (encoded.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            {
                QUASAR_ENGINE_ERROR("Cannot decode the image {}: it is larger than 2 GB", name);
                return std::nullopt;
            }

            int width = 0;
            int height = 0;
            int fileChannels = 0;
            // stb reads the bytes as unsigned characters, which hold the same values
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            const auto* data = reinterpret_cast<const stbi_uc*>(encoded.data());
            const std::unique_ptr<stbi_uc, PixelsDeleter> pixels(
                stbi_load_from_memory(data, static_cast<int>(encoded.size()), &width, &height, &fileChannels, static_cast<int>(Channels)));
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
}
