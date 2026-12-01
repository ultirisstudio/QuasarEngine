#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/RenderStatistics.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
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

        Quasar::Scope<Quasar::Shader> CreateShader(std::string_view text) const { return TestHelpers::CreateShader(GetContext(), text); }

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

TEST_CASE("A cube texture reads back the pixels of its 6 faces at a level")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::TextureCube> cube = context.CreateTextureCube({.Size = 8});
    REQUIRE(cube != nullptr);
    const Quasar::Scope<Quasar::Shader> shader = fixture.CreateShader(FacesShader);
    shader->SetFloat("u_Value", 0.25f);
    cube->BindImage(2, 0);
    context.DispatchCompute(*shader, {2, 2, 6});

    const std::vector<glm::vec4> pixels = cube->Read(0);

    REQUIRE(pixels.size() == 6 * 8 * 8);
    CHECK(pixels.at((3 * 64) + (2 * 8) + 5) == glm::vec4(3.0f, 0.25f, 5.0f, 1.0f));
    CHECK(pixels.at((5 * 64) + 63) == glm::vec4(5.0f, 0.25f, 7.0f, 1.0f));
    CHECK(cube->Read(3).size() == 6);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog missing;
    CHECK(cube->Read(4).empty());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("A cube texture of several layers holds a copy of a cube texture in each layer, which the shaders read as an array")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::TextureCube> cube = context.CreateTextureCube({.Size = 8});
    const Quasar::Scope<Quasar::TextureCube> array = context.CreateTextureCube({.Size = 8, .Layers = 3});
    const Quasar::Scope<Quasar::Shader> faces = fixture.CreateShader(FacesShader);
    const Quasar::Scope<Quasar::Shader> sample = fixture.CreateShader(R"(
#type compute
#version 450 core
layout(local_size_x = 1) in;
layout(binding = 4) uniform samplerCubeArray u_Cubes;
layout(std430, binding = 3) writeonly buffer Result
{
    vec4 u_Result[2];
};

void main()
{
    u_Result[0] = textureLod(u_Cubes, vec4(0.0, 0.0, 1.0, 1.0), 0.0);
    u_Result[1] = textureLod(u_Cubes, vec4(0.0, 0.0, 1.0, 2.0), 0.0);
}
)");
    const Quasar::Scope<Quasar::StorageBuffer> result = context.CreateStorageBuffer(2 * sizeof(glm::vec4), 3);
    REQUIRE(cube != nullptr);
    REQUIRE(array != nullptr);
    REQUIRE(sample != nullptr);
    REQUIRE(result != nullptr);
    CHECK(array->GetLevelCount() == 4);
    faces->SetFloat("u_Value", 0.75f);
    cube->BindImage(2, 0);
    context.DispatchCompute(*faces, {2, 2, 6});
    cube->GenerateMipmaps();

    array->CopyFrom(*cube, 1);
    const std::vector<glm::vec4> copied = array->Read(0);
    const std::vector<glm::vec4> original = cube->Read(0);
    REQUIRE(copied.size() == 3 * original.size());
    CHECK(std::all_of(copied.begin(), copied.begin() + static_cast<std::ptrdiff_t>(original.size()),
                      [](const glm::vec4& pixel) { return pixel == glm::vec4(0.0f); }));
    CHECK(std::equal(original.begin(), original.end(), copied.begin() + static_cast<std::ptrdiff_t>(original.size())));
    CHECK(array->Read(3).size() == 3 * 6);
    CHECK(array->Read(3)[6 + 4] == cube->Read(3)[4]);

    array->Bind(4);
    result->Bind();
    context.DispatchCompute(*sample, {1, 1, 1});
    std::array<glm::vec4, 2> read{};
    const std::vector<std::byte> bytes = result->Read();
    std::memcpy(read.data(), bytes.data(), sizeof(read));
    CHECK(read[0].y == 0.75f);
    CHECK(read[0].x == 4.0f);
    CHECK(read[1] == glm::vec4(0.0f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog refused;
    const Quasar::Scope<Quasar::TextureCube> other = context.CreateTextureCube({.Size = 4});
    REQUIRE(other != nullptr);
    array->CopyFrom(*cube, 3);
    array->CopyFrom(*other, 0);
    array->CopyFrom(*array, 0);
    GLint layers = 0;
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &layers);
    CHECK(context.CreateTextureCube({.Size = 8, .Layers = 0}) == nullptr);
    CHECK(context.CreateTextureCube({.Size = 8, .Layers = (static_cast<std::uint32_t>(layers) / 6) + 1}) == nullptr);
    CHECK(TestHelpers::CountErrors() == 5);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("A compute shader writes a level of a 2D texture as an image")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Texture2D> texture =
        context.CreateTexture2D({.Width = 4, .Height = 4, .Format = Quasar::TextureFormat::Rgba16F, .Mipmaps = false}, {});
    REQUIRE(texture != nullptr);
    const Quasar::Scope<Quasar::Shader> shader = fixture.CreateShader(R"(
#type compute
#version 450 core
layout(local_size_x = 4, local_size_y = 4) in;
layout(binding = 1, rgba16f) writeonly uniform image2D u_Image;

void main()
{
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    imageStore(u_Image, texel, vec4(float(texel.x), float(texel.y), 0.5, 1.0));
}
)");

    texture->BindImage(1, 0);
    context.DispatchCompute(*shader, {1, 1, 1});

    texture->Bind(6);
    glActiveTexture(GL_TEXTURE6);
    GLint name = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &name);
    std::vector<glm::vec4> pixels(16);
    glGetTextureImage(static_cast<GLuint>(name), 0, GL_RGBA, GL_FLOAT, static_cast<GLsizei>(pixels.size() * sizeof(glm::vec4)), pixels.data());
    CHECK(pixels.at((2 * 4) + 3) == glm::vec4(3.0f, 2.0f, 0.5f, 1.0f));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const Quasar::Scope<Quasar::Texture2D> colors = context.CreateTexture2D({.Width = 4, .Height = 4, .Mipmaps = false}, {});
    REQUIRE(colors != nullptr);
    const TestHelpers::ScopedLog refused;
    colors->BindImage(1, 0);
    texture->BindImage(1, 1);
    CHECK(TestHelpers::CountErrors() == 2);
}

TEST_CASE("An R32F texture keeps exact floats, and a compute shader reads one of its levels and writes the next one")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const std::array<float, 15> values{0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 0.123456789f, 1.2f, 1.3f, 1.4f, 1.5f};
    const Quasar::Scope<Quasar::Texture2D> texture = context.CreateTexture2D(
        {.Width = 5, .Height = 3, .Format = Quasar::TextureFormat::R32F, .Filter = Quasar::TextureFilter::Nearest}, std::as_bytes(std::span(values)));
    REQUIRE(texture != nullptr);
    CHECK(texture->GetLevelCount() == 3);
    const std::vector<glm::vec4> pixels = texture->Read(0);
    REQUIRE(pixels.size() == values.size());
    for (std::size_t index = 0; index < values.size(); ++index)
    {
        CAPTURE(index);
        CHECK(pixels[index] == glm::vec4(values.at(index), 0.0f, 0.0f, 1.0f));
    }

    const Quasar::Scope<Quasar::Shader> shader = fixture.CreateShader(R"(
#type compute
#version 450 core
layout(local_size_x = 2, local_size_y = 1) in;
layout(binding = 0, r32f) readonly uniform image2D u_Source;
layout(binding = 1, r32f) writeonly uniform image2D u_Target;

void main()
{
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    imageStore(u_Target, texel, imageLoad(u_Source, texel * 2) * 10.0);
}
)");
    REQUIRE(shader != nullptr);
    texture->BindImage(0, 0);
    texture->BindImage(1, 1);
    context.DispatchCompute(*shader, {1, 1, 1});
    const std::vector<glm::vec4> level = texture->Read(1);
    REQUIRE(level.size() == 2);
    CHECK(TestHelpers::IsNear(level[0].x, 1.0f));
    CHECK(TestHelpers::IsNear(level[1].x, 3.0f));
    CHECK(texture->Read(2).size() == 1);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog missing;
    CHECK(texture->Read(3).empty());
    CHECK(TestHelpers::CountErrors() == 1);
}

namespace
{
    constexpr std::string_view VolumeShader = R"(
#type compute
#version 450 core
layout(local_size_x = 4, local_size_y = 2) in;
layout(binding = 1, rgba16f) writeonly uniform image3D u_Volume;

void main()
{
    ivec3 texel = ivec3(gl_GlobalInvocationID);
    imageStore(u_Volume, texel, vec4(vec3(texel), 1.0));
}
)";

    constexpr std::string_view SampleShader = R"(
#type compute
#version 450 core
layout(local_size_x = 1) in;
layout(binding = 3) uniform sampler3D u_Volume;
layout(binding = 1, rgba16f) writeonly uniform image3D u_Sample;

void main()
{
    imageStore(u_Sample, ivec3(0), texture(u_Volume, vec3(0.5, 0.75, 5.0 / 6.0)));
}
)";
}

TEST_CASE("A compute shader writes a 3D texture, which the next dispatches read with linear filtering")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Texture3D> volume = context.CreateTexture3D({.Width = 4, .Height = 2, .Depth = 3});
    const Quasar::Scope<Quasar::Texture3D> sample = context.CreateTexture3D({});
    REQUIRE(volume != nullptr);
    REQUIRE(sample != nullptr);
    CHECK(volume->Read() == std::vector<glm::vec4>(24, glm::vec4(0.0f)));

    volume->BindImage(1);
    context.DispatchCompute(*fixture.CreateShader(VolumeShader), {1, 1, 3});
    volume->Bind(3);
    sample->BindImage(1);
    context.DispatchCompute(*fixture.CreateShader(SampleShader), {1, 1, 1});

    const std::vector<glm::vec4> pixels = volume->Read();
    REQUIRE(pixels.size() == 24);
    CHECK(pixels[(2 * 8) + (1 * 4) + 3] == glm::vec4(3.0f, 1.0f, 2.0f, 1.0f));
    const glm::vec4 blended = sample->Read().at(0);
    CHECK(TestHelpers::IsNear(blended.x, 1.5f, 1e-3f));
    CHECK(TestHelpers::IsNear(blended.y, 1.0f, 1e-3f));
    CHECK(TestHelpers::IsNear(blended.z, 2.0f, 1e-3f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A 3D texture is refused at a size of 0 or above the limit, and as an image at a unit out of range or in sRGB")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    GLint limit = 0;
    glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &limit);

    CHECK(context.CreateTexture3D({.Width = 4, .Height = 0, .Depth = 4}) == nullptr);
    CHECK(TestHelpers::CountErrors("0x4") == 1);
    CHECK(context.CreateTexture3D({.Width = 4, .Height = 4, .Depth = static_cast<std::uint32_t>(limit) + 1}) == nullptr);
    CHECK(TestHelpers::CountErrors("OpenGL allows at most") == 1);

    const Quasar::Scope<Quasar::Texture3D> colors = context.CreateTexture3D({.Format = Quasar::TextureFormat::Srgba8});
    REQUIRE(colors != nullptr);
    colors->BindImage(0);
    CHECK(TestHelpers::CountErrors("Srgba8") == 1);
    GLint units = 0;
    glGetIntegerv(GL_MAX_IMAGE_UNITS, &units);
    const Quasar::Scope<Quasar::Texture3D> volume = context.CreateTexture3D({});
    REQUIRE(volume != nullptr);
    volume->BindImage(static_cast<std::uint32_t>(units));
    CHECK(TestHelpers::CountErrors("image unit") == 1);
    CHECK(glGetError() == GL_NO_ERROR);
}
