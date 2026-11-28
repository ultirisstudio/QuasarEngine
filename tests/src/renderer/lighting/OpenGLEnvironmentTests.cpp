#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/EnvironmentMap.h>

#include <doctest/doctest.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <utility>
#include <vector>

using TestHelpers::IsNear;

namespace
{
    constexpr std::uint32_t PanoramaWidth = 64;
    constexpr std::uint32_t PanoramaHeight = 32;
    constexpr std::uint32_t SkySize = 32;
    constexpr std::size_t TopFace = 2;
    constexpr std::size_t BottomFace = 3;

    Quasar::Scope<Quasar::TextureCube> CreateSky(Quasar::GraphicsContext& context, glm::vec3 top, glm::vec3 bottom)
    {
        std::vector<glm::vec4> pixels;
        for (std::uint32_t y = 0; y < PanoramaHeight; ++y)
        {
            for (std::uint32_t x = 0; x < PanoramaWidth; ++x)
            {
                pixels.emplace_back(y < PanoramaHeight / 2 ? top : bottom, 1.0f);
            }
        }
        const Quasar::Scope<Quasar::Texture2D> panorama = context.CreateTexture2D(
            {.Width = PanoramaWidth, .Height = PanoramaHeight, .Format = Quasar::TextureFormat::Rgba16F, .Mipmaps = false}, std::as_bytes(std::span(pixels)));
        REQUIRE(panorama != nullptr);
        Quasar::Scope<Quasar::TextureCube> sky = Quasar::CreateEnvironmentMap(context, *panorama, SkySize);
        REQUIRE(sky != nullptr);
        return sky;
    }

    glm::vec3 GetFaceAverage(const std::vector<glm::vec4>& pixels, std::size_t face)
    {
        const std::size_t faceSize = pixels.size() / 6;
        glm::vec3 sum(0.0f);
        for (std::size_t index = face * faceSize; index < (face + 1) * faceSize; ++index)
        {
            sum += glm::vec3(pixels[index]);
        }
        return sum / static_cast<float>(faceSize);
    }
}

TEST_CASE("The light of a sky of one color is that color at every roughness and for every surface")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    const glm::vec3 color(2.0f, 1.0f, 0.5f);

    const Quasar::Scope<Quasar::Environment> environment = Quasar::Environment::Create(context, CreateSky(context, color, color));
    REQUIRE(environment != nullptr);

    const Quasar::TextureCube& reflections = environment->GetReflections();
    CHECK(reflections.GetSpecification().Size == SkySize);
    CHECK(environment->GetRoughLevel() == Quasar::Environment::MaxRoughLevel);
    for (std::uint32_t level = 0; level < reflections.GetLevelCount(); ++level)
    {
        CAPTURE(level);
        for (const glm::vec4& pixel : reflections.Read(level))
        {
            REQUIRE(IsNear(glm::vec3(pixel), color, 0.01f));
        }
    }
    CHECK(IsNear(environment->GetDiffuse().GetDiffuseLight({0.0f, 1.0f, 0.0f}), color, 0.01f));
    CHECK(IsNear(environment->GetDiffuse().GetDiffuseLight({0.0f, 0.0f, -1.0f}), color, 0.01f));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The reflections of a sky lit from above blur the horizon as the roughness grows, and its diffuse light comes from above")
{
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();

    const Quasar::Scope<Quasar::Environment> environment = Quasar::Environment::Create(context, CreateSky(context, glm::vec3(1.0f), glm::vec3(0.0f)));
    REQUIRE(environment != nullptr);

    const std::vector<glm::vec4> sharp = environment->GetReflections().Read(0);
    const std::vector<glm::vec4> rough = environment->GetReflections().Read(environment->GetRoughLevel());
    CHECK(IsNear(GetFaceAverage(sharp, TopFace), glm::vec3(1.0f), 0.01f));
    CHECK(IsNear(GetFaceAverage(sharp, BottomFace), glm::vec3(0.0f), 0.01f));
    CHECK(GetFaceAverage(rough, TopFace).x < 0.99f);
    CHECK(GetFaceAverage(rough, TopFace).x > 0.9f);
    CHECK(GetFaceAverage(rough, BottomFace).x > 0.005f);
    CHECK(GetFaceAverage(rough, BottomFace).x < 0.1f);

    CHECK(IsNear(environment->GetDiffuse().GetDiffuseLight({0.0f, 1.0f, 0.0f}).x, 1.0f, 0.03f));
    CHECK(IsNear(environment->GetDiffuse().GetDiffuseLight({1.0f, 0.0f, 0.0f}).x, 0.5f, 0.03f));
    CHECK(IsNear(environment->GetDiffuse().GetDiffuseLight({0.0f, -1.0f, 0.0f}).x, 0.0f, 0.03f));
}

TEST_CASE("The reflection level goes faster through the smooth roughnesses and stops at the roughest level")
{
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    const Quasar::Scope<Quasar::Environment> environment = Quasar::Environment::Create(context, CreateSky(context, glm::vec3(1.0f), glm::vec3(1.0f)));
    REQUIRE(environment != nullptr);

    CHECK(IsNear(environment->GetReflectionLevel(0.0f), 0.0f));
    CHECK(IsNear(environment->GetReflectionLevel(0.5f), 3.75f));
    CHECK(IsNear(environment->GetReflectionLevel(1.0f), 5.0f));
    CHECK(IsNear(environment->GetReflectionLevel(2.0f), 5.0f));
}

TEST_CASE("An environment needs a sky with mipmaps and a file that can be read")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();

    CHECK(Quasar::Environment::Create(context, nullptr) == nullptr);
    CHECK(Quasar::Environment::Create(context, context.CreateTextureCube({.Size = 8, .Mipmaps = false})) == nullptr);
    CHECK(Quasar::Environment::Load(context, std::filesystem::temp_directory_path() / "Missing.hdr") == nullptr);
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
