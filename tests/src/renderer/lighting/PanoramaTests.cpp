#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"

#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/lighting/Panorama.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

namespace
{
    constexpr std::uint32_t Width = 64;
    constexpr std::uint32_t Height = 32;

    Quasar::HdrImage CreateSky(float value)
    {
        Quasar::HdrImage image{.Width = Width, .Height = Height, .Pixels = {}};
        for (std::size_t pixel = 0; pixel < std::size_t{Width} * Height; ++pixel)
        {
            image.Pixels.insert(image.Pixels.end(), {value, value, value, 1.0f});
        }
        return image;
    }

    void SetPixel(Quasar::HdrImage& image, std::size_t column, std::size_t row, glm::vec3 color)
    {
        const std::size_t first = ((row * Width) + column) * 4;
        image.Pixels.at(first) = color.x;
        image.Pixels.at(first + 1) = color.y;
        image.Pixels.at(first + 2) = color.z;
    }

    glm::vec3 GetPixel(const Quasar::HdrImage& image, std::size_t column, std::size_t row)
    {
        const std::size_t first = ((row * Width) + column) * 4;
        return {image.Pixels.at(first), image.Pixels.at(first + 1), image.Pixels.at(first + 2)};
    }

    glm::vec3 GetDirection(std::size_t column, std::size_t row)
    {
        const float polar = (static_cast<float>(row) + 0.5f) * std::numbers::pi_v<float> / static_cast<float>(Height);
        const float turn = (((static_cast<float>(column) + 0.5f) / static_cast<float>(Width)) - 0.5f) * 2.0f * std::numbers::pi_v<float>;
        return {std::sin(polar) * std::sin(turn), std::cos(polar), -std::sin(polar) * std::cos(turn)};
    }

    float GetSolidAngle(std::size_t row)
    {
        const float polar = (static_cast<float>(row) + 0.5f) * std::numbers::pi_v<float> / static_cast<float>(Height);
        return 2.0f * std::numbers::pi_v<float> * std::numbers::pi_v<float> / static_cast<float>(Width * Height) * std::sin(polar);
    }

    float GetLuminance(glm::vec3 color)
    {
        return glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    }
}

TEST_CASE("A panorama keeps its values in the range of its textures, without numbers that are not numbers or negative")
{
    Quasar::HdrImage image{.Width = 2,
                           .Height = 1,
                           .Pixels = {std::numeric_limits<float>::quiet_NaN(), -1.0f, 1.0e6f, 1.0f, std::numeric_limits<float>::infinity(), 2.0f, 0.5f, 1.0f}};

    CHECK_FALSE(Quasar::PreparePanorama(image, {.SunThreshold = 0.0f, .Normalize = false}).has_value());

    CHECK(image.Pixels == std::vector<float>{0.0f, 0.0f, Quasar::MaxPanoramaValue, 1.0f, Quasar::MaxPanoramaValue, 2.0f, 0.5f, 1.0f});
}

TEST_CASE("The sun of a panorama is lowered to its threshold and given back with its direction, its color and the intensity of its light")
{
    Quasar::HdrImage image = CreateSky(1.0f);
    const glm::vec3 sunColor = glm::vec3(1.0f, 0.9f, 0.8f) * 100000.0f;
    SetPixel(image, 40, 8, sunColor);
    SetPixel(image, 41, 8, sunColor * 0.5f);
    SetPixel(image, 5, 4, glm::vec3(500.0f));

    const std::optional<Quasar::PanoramaSun> sun = Quasar::PreparePanorama(image, {.SunThreshold = 50.0f, .Normalize = false});

    REQUIRE(sun.has_value());
    const glm::vec3 between = glm::normalize(GetDirection(40, 8) + GetDirection(41, 8));
    CHECK(glm::dot(sun->Direction, between) > 0.999f);
    CHECK(glm::dot(sun->Direction, GetDirection(40, 8)) > glm::dot(sun->Direction, GetDirection(41, 8)));
    CHECK(TestHelpers::IsNear(sun->Color, glm::vec3(1.0f, 0.9f, 0.8f)));
    const float expected = 1.5f * 100000.0f * GetSolidAngle(8) / std::numbers::pi_v<float>;
    CHECK(TestHelpers::IsNear(sun->Intensity / expected, 1.0f, 0.01f));
    CHECK(TestHelpers::IsNear(GetLuminance(GetPixel(image, 40, 8)), 50.0f, 1e-3f));
    CHECK(TestHelpers::IsNear(glm::normalize(GetPixel(image, 40, 8)), glm::normalize(sunColor)));
    CHECK(GetPixel(image, 5, 4) == glm::vec3(500.0f));
    CHECK(GetPixel(image, 0, 0) == glm::vec3(1.0f));
}

TEST_CASE("A panorama without a pixel above its threshold, or with a threshold of 0, keeps its sun")
{
    Quasar::HdrImage clipped = CreateSky(1.0f);
    SetPixel(clipped, 40, 8, glm::vec3(40.0f));
    CHECK_FALSE(Quasar::PreparePanorama(clipped, {.SunThreshold = 50.0f, .Normalize = false}).has_value());
    CHECK(GetPixel(clipped, 40, 8) == glm::vec3(40.0f));

    Quasar::HdrImage bright = CreateSky(1.0f);
    SetPixel(bright, 40, 8, glm::vec3(100000.0f));
    CHECK_FALSE(Quasar::PreparePanorama(bright, {.SunThreshold = 0.0f, .Normalize = false}).has_value());
    CHECK(GetPixel(bright, 40, 8) == glm::vec3(Quasar::MaxPanoramaValue));
}

TEST_CASE("A normalized panorama lights a surface facing up as a light of intensity 1, whatever its brightness, and its sun is scaled the same")
{
    Quasar::HdrImage dim = CreateSky(0.5f);
    Quasar::HdrImage bright = CreateSky(4.0f);
    SetPixel(bright, 0, Height - 1, glm::vec3(100.0f));

    CHECK_FALSE(Quasar::PreparePanorama(dim, {}).has_value());
    CHECK_FALSE(Quasar::PreparePanorama(bright, {}).has_value());

    CHECK(TestHelpers::IsNear(GetPixel(dim, 0, 0).x, 1.0f, 0.01f));
    CHECK(TestHelpers::IsNear(GetPixel(bright, 10, 10).x, 1.0f, 0.01f));
    CHECK(TestHelpers::IsNear(GetPixel(bright, 0, Height - 1).x / 25.0f, 1.0f, 0.01f));

    Quasar::HdrImage sunny = CreateSky(2.0f);
    SetPixel(sunny, 40, 8, glm::vec3(100000.0f));
    Quasar::HdrImage kept = sunny;
    const std::optional<Quasar::PanoramaSun> normalized = Quasar::PreparePanorama(sunny, {});
    const std::optional<Quasar::PanoramaSun> raw = Quasar::PreparePanorama(kept, {.Normalize = false});
    REQUIRE(normalized.has_value());
    REQUIRE(raw.has_value());
    CHECK(TestHelpers::IsNear(normalized->Intensity / raw->Intensity, GetPixel(sunny, 0, 0).x / GetPixel(kept, 0, 0).x, 1e-4f));
}

TEST_CASE("A panorama without light from above is not normalized")
{
    const TestHelpers::ScopedLog log;
    Quasar::HdrImage image = CreateSky(0.0f);
    SetPixel(image, 0, Height - 1, glm::vec3(3.0f));

    CHECK_FALSE(Quasar::PreparePanorama(image, {}).has_value());

    CHECK(GetPixel(image, 0, Height - 1) == glm::vec3(3.0f));
    CHECK(TestHelpers::CountWarnings("no light from above") == 1);
}
