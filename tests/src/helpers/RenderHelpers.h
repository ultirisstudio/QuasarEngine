#pragma once

#include <quasar/core/Base.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace TestHelpers
{
    using Color = std::array<int, 4>;

    inline bool IsNear(const Color& color, const Color& expected, int tolerance = 1)
    {
        return std::ranges::equal(color, expected, [tolerance](int value, int other) { return std::abs(value - other) <= tolerance; });
    }

    inline Color ReadWindowPixel(int x, int y)
    {
        std::array<std::uint8_t, 4> pixel{};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return {pixel[0], pixel[1], pixel[2], pixel[3]};
    }

    inline Color ReadColor(Quasar::Framebuffer& framebuffer, int x, int y)
    {
        framebuffer.Bind();
        const Color color = ReadWindowPixel(x, static_cast<int>(framebuffer.GetSpecification().Height) - 1 - y);
        framebuffer.Unbind();
        return color;
    }

    inline Quasar::Scope<Quasar::Shader> CreateShader(Quasar::GraphicsContext& context, std::string_view text, std::string_view name = "Test")
    {
        const std::optional<Quasar::ShaderSpecification> specification = Quasar::ShaderSpecification::Parse(std::string(name), text);
        REQUIRE(specification.has_value());
        Quasar::Scope<Quasar::Shader> shader = context.CreateShader(*specification);
        REQUIRE(shader != nullptr);
        return shader;
    }

    inline Quasar::Scope<Quasar::Texture2D> CreatePanorama(Quasar::GraphicsContext& context, glm::uvec2 size,
                                                           const std::function<glm::vec4(glm::uvec2)>& pixelAt)
    {
        std::vector<glm::vec4> pixels;
        pixels.reserve(std::size_t{size.x} * size.y);
        for (std::uint32_t y = 0; y < size.y; ++y)
        {
            for (std::uint32_t x = 0; x < size.x; ++x)
            {
                pixels.push_back(pixelAt({x, y}));
            }
        }
        Quasar::Scope<Quasar::Texture2D> panorama = context.CreateTexture2D(
            {.Width = size.x, .Height = size.y, .Format = Quasar::TextureFormat::Rgba16F, .Mipmaps = false}, std::as_bytes(std::span(pixels)));
        REQUIRE(panorama != nullptr);
        return panorama;
    }

    inline Quasar::Scope<Quasar::Environment> CreateHorizonEnvironment(Quasar::GraphicsContext& context, glm::vec3 above, glm::vec3 below,
                                                                       std::uint32_t skySize = 32)
    {
        constexpr glm::uvec2 size(64, 32);
        const Quasar::Scope<Quasar::Texture2D> panorama =
            CreatePanorama(context, size, [&](glm::uvec2 pixel) { return glm::vec4(pixel.y < size.y / 2 ? above : below, 1.0f); });
        Quasar::Scope<Quasar::Environment> environment = Quasar::Environment::FromPanorama(context, *panorama, skySize);
        REQUIRE(environment != nullptr);
        return environment;
    }

    inline std::uint8_t ReadRed8(GLuint texture, int x, int y)
    {
        GLint alignment = 4;
        glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        std::uint8_t red = 0;
        glGetTextureSubImage(texture, 0, x, y, 0, 1, 1, 1, GL_RED, GL_UNSIGNED_BYTE, sizeof(red), &red);
        glPixelStorei(GL_PACK_ALIGNMENT, alignment);
        return red;
    }
}
