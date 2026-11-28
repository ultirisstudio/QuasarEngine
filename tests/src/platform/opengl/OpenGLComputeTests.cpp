#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/GraphicsContext.h>
#include <quasar/renderer/Pipeline.h>
#include <quasar/renderer/RenderStatistics.h>
#include <quasar/renderer/Shader.h>
#include <quasar/renderer/Texture.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace
{
    constexpr std::string_view FacesShader = R"(
#type compute
#version 450 core
layout(local_size_x = 4, local_size_y = 4) in;
layout(binding = 2, rgba16f) writeonly uniform imageCube u_Cube;
uniform float u_Value;

void main()
{
    ivec3 texel = ivec3(gl_GlobalInvocationID);
    imageStore(u_Cube, texel, vec4(float(texel.z), u_Value, float(texel.x), 1.0));
}
)";

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext()) { REQUIRE(m_Window != nullptr); }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }

        Quasar::Scope<Quasar::Shader> CreateShader(std::string_view text) const
        {
            const std::optional<Quasar::ShaderSpecification> specification = Quasar::ShaderSpecification::Parse("Test", text);
            REQUIRE(specification.has_value());
            Quasar::Scope<Quasar::Shader> shader = GetContext().CreateShader(*specification);
            REQUIRE(shader != nullptr);
            return shader;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
    };

    glm::vec4 ReadTexel(Quasar::TextureCube& texture, int face, int x, int y, int level = 0)
    {
        texture.Bind(7);
        glActiveTexture(GL_TEXTURE7);
        GLint name = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &name);
        glm::vec4 texel(0.0f);
        glGetTextureSubImage(static_cast<GLuint>(name), level, x, y, face, 1, 1, 1, GL_RGBA, GL_FLOAT, sizeof(texel), &texel);
        return texel;
    }
}

TEST_CASE("A compute shader writes the 6 faces of a cube texture, and the next reads see what it wrote")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::TextureCube> cube = context.CreateTextureCube({.Size = 8});
    REQUIRE(cube != nullptr);
    CHECK(cube->GetLevelCount() == 4);
    CHECK(ReadTexel(*cube, 2, 1, 1) == glm::vec4(0.0f));
    const Quasar::Scope<Quasar::Shader> shader = fixture.CreateShader(FacesShader);
    CHECK(shader->IsCompute());

    shader->SetFloat("u_Value", 0.5f);
    cube->BindImage(2, 0);
    context.DispatchCompute(*shader, {2, 2, 6});
    context.EndFrame();

    CHECK(context.GetFrameStatistics().Dispatches == 1);
    for (int face = 0; face < 6; ++face)
    {
        CAPTURE(face);
        CHECK(ReadTexel(*cube, face, 5, 2) == glm::vec4(static_cast<float>(face), 0.5f, 5.0f, 1.0f));
    }

    cube->GenerateMipmaps();
    const glm::vec4 smallest = ReadTexel(*cube, 4, 0, 0, 3);
    CHECK(TestHelpers::IsNear(smallest.x, 4.0f, 1e-3f));
    CHECK(TestHelpers::IsNear(smallest.z, 3.5f, 1e-3f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A cube texture without mipmaps has one level, and is refused at the size 0 or above the limit")
{
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    {
        const TestHelpers::ScopedLog log;
        const Quasar::Scope<Quasar::TextureCube> cube = context.CreateTextureCube({.Size = 16, .Format = Quasar::TextureFormat::Rgba8, .Mipmaps = false});
        REQUIRE(cube != nullptr);
        CHECK(cube->GetLevelCount() == 1);
        cube->GenerateMipmaps();
        CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
    }
    GLint maxSize = 0;
    glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE, &maxSize);
    for (const std::uint32_t size : {0U, static_cast<std::uint32_t>(maxSize) + 1})
    {
        const TestHelpers::ScopedLog log;
        CAPTURE(size);
        CHECK(context.CreateTextureCube({.Size = size}) == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}

TEST_CASE("A cube texture refuses to be an image at a level it does not have, at a unit out of range or in sRGB")
{
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::TextureCube> cube = context.CreateTextureCube({.Size = 4});
    const Quasar::Scope<Quasar::TextureCube> colors = context.CreateTextureCube({.Size = 4, .Format = Quasar::TextureFormat::Srgba8});
    REQUIRE(cube != nullptr);
    REQUIRE(colors != nullptr);
    GLint units = 0;
    glGetIntegerv(GL_MAX_IMAGE_UNITS, &units);

    for (const auto& bind :
         std::vector<void (*)(Quasar::TextureCube&, Quasar::TextureCube&, std::uint32_t)>{
             [](Quasar::TextureCube& texture, Quasar::TextureCube&, std::uint32_t) { texture.BindImage(0, 3); },
             [](Quasar::TextureCube& texture, Quasar::TextureCube&, std::uint32_t limit) { texture.BindImage(limit, 0); },
             [](Quasar::TextureCube&, Quasar::TextureCube& srgb, std::uint32_t) { srgb.BindImage(0, 0); }})
    {
        const TestHelpers::ScopedLog log;
        bind(*cube, *colors, static_cast<std::uint32_t>(units));
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("Only a compute shader is dispatched, over at most 65535 groups per axis, and a compute shader makes no pipeline")
{
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Shader> compute = fixture.CreateShader(FacesShader);
    const Quasar::Scope<Quasar::Shader> drawing = fixture.CreateShader("#type vertex\n#version 450 core\nvoid main() { gl_Position = vec4(0.0); }\n");

    for (const auto& dispatch :
         std::vector<void (*)(Quasar::GraphicsContext&, Quasar::Shader&, Quasar::Shader&)>{
             [](Quasar::GraphicsContext& target, Quasar::Shader&, Quasar::Shader& shader) { target.DispatchCompute(shader, {1, 1, 1}); },
             [](Quasar::GraphicsContext& target, Quasar::Shader& shader, Quasar::Shader&) { target.DispatchCompute(shader, {65536, 1, 1}); }})
    {
        const TestHelpers::ScopedLog log;
        dispatch(context, *compute, *drawing);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        context.DispatchCompute(*compute, {0, 1, 1});
        CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
    }
    context.EndFrame();
    CHECK(context.GetFrameStatistics().Dispatches == 0);

    const TestHelpers::ScopedLog log;
    CHECK(context.CreatePipeline({.Shader = compute.get()}) == nullptr);
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
