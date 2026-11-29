#include "helpers/LogHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Image.h>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <vector>

using Quasar::Image;

namespace
{
    // 2x2: red, half transparent green, then transparent blue and (10, 20, 30, 40)
    constexpr std::array<unsigned char, 83> RgbaPng{
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00,
        0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xB6, 0x0D, 0x24, 0x00, 0x00, 0x00, 0x1A, 0x49, 0x44, 0x41, 0x54, 0x78,
        0xDA, 0x63, 0xF8, 0xCF, 0xC0, 0xF0, 0x9F, 0xE1, 0x3F, 0x43, 0x03, 0x03, 0x03, 0xC3, 0x7F, 0x06, 0x2E, 0x11, 0x39, 0x0D, 0x00,
        0x36, 0xA9, 0x04, 0xE1, 0xF4, 0x7A, 0x5A, 0xDB, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };

    // 1x2 without alpha: (1, 2, 3) above (250, 251, 252)
    constexpr std::array<unsigned char, 73> RgbPng{
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, 0x08,
        0x02, 0x00, 0x00, 0x00, 0x16, 0xE3, 0x21, 0x70, 0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0x60, 0x64, 0x62, 0x66, 0xF8, 0xF5,
        0xFB, 0x0F, 0x00, 0x06, 0x0A, 0x02, 0xF8, 0xA4, 0x29, 0x76, 0x42, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };

    // 3x1 grayscale: 0, 100 and 255
    constexpr std::array<unsigned char, 69> GrayPng{
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00,
        0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0x3E, 0x8B, 0x4B, 0x68, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0x60, 0x48,
        0xF9, 0x0F, 0x00, 0x01, 0xCB, 0x01, 0x64, 0x6F, 0xF3, 0x01, 0xAE, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };

    template <std::size_t Size>
    std::span<const std::byte> AsBytes(const std::array<unsigned char, Size>& data)
    {
        return std::as_bytes(std::span(data));
    }

    std::vector<std::byte> ToBytes(std::initializer_list<int> values)
    {
        std::vector<std::byte> bytes;
        for (const int value : values)
        {
            bytes.push_back(static_cast<std::byte>(value));
        }
        return bytes;
    }
}

TEST_CASE("An image is decoded into 4 bytes per pixel, from the top row")
{
    const TestHelpers::ScopedLog log;

    const std::optional<Image> image = Image::FromMemory(AsBytes(RgbaPng));

    REQUIRE(image.has_value());
    CHECK(image->Width == 2);
    CHECK(image->Height == 2);
    CHECK(image->Pixels == ToBytes({255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 0, 10, 20, 30, 40}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("An image without alpha is opaque, and a grayscale image has the same red, green and blue")
{
    const TestHelpers::ScopedLog log;

    const std::optional<Image> rgb = Image::FromMemory(AsBytes(RgbPng));
    const std::optional<Image> gray = Image::FromMemory(AsBytes(GrayPng));

    REQUIRE(rgb.has_value());
    CHECK(rgb->Width == 1);
    CHECK(rgb->Height == 2);
    CHECK(rgb->Pixels == ToBytes({1, 2, 3, 255, 250, 251, 252, 255}));
    REQUIRE(gray.has_value());
    CHECK(gray->Width == 3);
    CHECK(gray->Height == 1);
    CHECK(gray->Pixels == ToBytes({0, 0, 0, 255, 100, 100, 100, 255, 255, 255, 255, 255}));
}

TEST_CASE("An image is decoded from a file")
{
    const TestHelpers::ScopedLog log;
    const std::span<const std::byte> bytes = AsBytes(RgbaPng);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const TestHelpers::TemporaryFile file("Sprite.png", std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));

    const std::optional<Image> image = Image::FromFile(file.GetPath());

    REQUIRE(image.has_value());
    CHECK(image->Pixels == Image::FromMemory(bytes)->Pixels);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("Data that is not an image, a truncated or empty image or a missing file gives no image")
{
    const std::vector<std::byte> text = ToBytes({'Q', 'u', 'a', 's', 'a', 'r'});
    const TestHelpers::TemporaryFolder folder;

    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Image::FromMemory(text).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Image::FromMemory(AsBytes(RgbaPng).first(40)).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Image::FromMemory({}).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        const TestHelpers::TemporaryFile empty("Empty.png", "");
        CHECK_FALSE(Image::FromFile(empty.GetPath()).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Image::FromFile(folder.GetPath() / "Missing.png").has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}

TEST_CASE("Combining channels takes the red of each source, or a value, into the red, green, blue and alpha of a new image")
{
    const TestHelpers::ScopedLog log;
    const Image first{.Width = 2, .Height = 1, .Pixels = ToBytes({10, 99, 99, 99, 20, 99, 99, 99})};
    const Image second{.Width = 2, .Height = 1, .Pixels = ToBytes({30, 0, 0, 0, 40, 0, 0, 0})};

    const std::optional<Image> combined = Image::CombineChannels({{{.Source = &second}, {.Value = 7}, {.Source = &first}, {}}});

    REQUIRE(combined.has_value());
    CHECK(combined->Width == 2);
    CHECK(combined->Height == 1);
    CHECK(combined->Pixels == ToBytes({30, 7, 10, 255, 40, 7, 20, 255}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Channels are not combined without a source, from sources of different sizes, or from a source with too few pixels")
{
    const Image wide{.Width = 2, .Height = 1, .Pixels = ToBytes({1, 1, 1, 1, 2, 2, 2, 2})};
    const Image tall{.Width = 1, .Height = 2, .Pixels = ToBytes({1, 1, 1, 1, 2, 2, 2, 2})};
    const Image truncated{.Width = 2, .Height = 1, .Pixels = ToBytes({1, 1, 1, 1})};

    for (const std::array<Quasar::ImageChannel, 4>& channels :
         {std::array<Quasar::ImageChannel, 4>{}, std::array<Quasar::ImageChannel, 4>{{{.Source = &wide}, {.Source = &tall}, {}, {}}},
          std::array<Quasar::ImageChannel, 4>{{{.Source = &wide}, {}, {.Source = &truncated}, {}}}})
    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Image::CombineChannels(channels).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}

TEST_CASE("A Radiance HDR image is decoded into linear floats that can go above 1")
{
    const TestHelpers::ScopedLog log;
    const std::string header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n";
    std::vector<std::byte> hdr;
    for (const char character : header)
    {
        hdr.push_back(static_cast<std::byte>(character));
    }
    for (const int value : {128, 64, 32, 129, 128, 128, 128, 131})
    {
        hdr.push_back(static_cast<std::byte>(value));
    }

    const std::optional<Quasar::HdrImage> image = Quasar::HdrImage::FromMemory(hdr);

    REQUIRE(image.has_value());
    CHECK(image->Width == 2);
    CHECK(image->Height == 1);
    CHECK(image->Pixels == std::vector<float>{1.0f, 0.5f, 0.25f, 1.0f, 4.0f, 4.0f, 4.0f, 1.0f});

    std::string content;
    for (const std::byte value : hdr)
    {
        content.push_back(static_cast<char>(value));
    }
    const TestHelpers::TemporaryFile file("Sky.hdr", content);
    const std::optional<Quasar::HdrImage> read = Quasar::HdrImage::FromFile(file.GetPath());
    REQUIRE(read.has_value());
    CHECK(read->Pixels == image->Pixels);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("An 8-bit image is decoded as HDR with linear colors, and data that is not an image gives no HDR image")
{
    {
        const TestHelpers::ScopedLog log;
        const std::optional<Quasar::HdrImage> gray = Quasar::HdrImage::FromMemory(AsBytes(GrayPng));
        REQUIRE(gray.has_value());
        CHECK(gray->Width == 3);
        CHECK(gray->Pixels.at(0) == 0.0f);
        CHECK(gray->Pixels.at(8) == 1.0f);
        CHECK(gray->Pixels.at(4) > 0.1f);
        CHECK(gray->Pixels.at(4) < 0.2f);
    }
    for (const std::vector<std::byte>& data : {ToBytes({1, 2, 3}), std::vector<std::byte>{}})
    {
        const TestHelpers::ScopedLog log;
        CHECK_FALSE(Quasar::HdrImage::FromMemory(data).has_value());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    const TestHelpers::ScopedLog log;
    CHECK_FALSE(Quasar::HdrImage::FromFile(std::filesystem::temp_directory_path() / "Missing.hdr").has_value());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("An image written as a PNG file is decoded with the same pixels, and an image without pixels is not written")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    Image image{.Width = 2, .Height = 1, .Pixels = {}};
    for (const int value : {10, 20, 30, 255, 200, 150, 100, 50})
    {
        image.Pixels.push_back(static_cast<std::byte>(value));
    }

    REQUIRE(image.WritePng(folder.GetPath() / "Image.png"));
    const std::optional<Image> read = Image::FromFile(folder.GetPath() / "Image.png");
    REQUIRE(read.has_value());
    CHECK(read->Width == 2);
    CHECK(read->Height == 1);
    CHECK(read->Pixels == image.Pixels);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    CHECK_FALSE(Image{}.WritePng(folder.GetPath() / "Empty.png"));
    CHECK_FALSE(std::filesystem::exists(folder.GetPath() / "Empty.png"));
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
