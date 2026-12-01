#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/OcclusionCulling.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/api/VertexArray.h>
#include <quasar/renderer/api/VertexLayout.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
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
#include <utility>
#include <vector>

namespace
{
    constexpr std::string_view DepthShader = R"(
#type vertex
#version 450 core

void main()
{
    const vec2 positions[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    gl_Position = vec4(positions[gl_VertexID], 0.0, 1.0);
}

#type fragment
#version 450 core

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    gl_FragDepth = float((pixel.x * 7 + pixel.y * 13) % 17) / 17.0;
}
)";

    std::size_t GetIndex(int x, int y, int width)
    {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) + static_cast<std::size_t>(x);
    }

    float GetWrittenDepth(int x, int y)
    {
        return static_cast<float>(((x * 7) + (y * 13)) % 17) / 17.0f;
    }

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Renderer = Quasar::Renderer::Create(GetContext());
            m_Culling = Quasar::OcclusionCulling::Create(GetContext());
            m_Quad = Quasar::Mesh::Create(GetContext(), Quasar::Primitives::CreateQuad());
            REQUIRE(m_Renderer != nullptr);
            REQUIRE(m_Culling != nullptr);
            REQUIRE(m_Quad != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        Quasar::Renderer& GetRenderer() const { return *m_Renderer; }
        Quasar::OcclusionCulling& GetCulling() const { return *m_Culling; }
        const Quasar::Mesh& GetQuad() const { return *m_Quad; }

        Quasar::PlacedObject Place(const glm::mat4& transform) const
        {
            const std::optional<Quasar::PlacedObject> object = m_Renderer->PlaceObject(transform);
            REQUIRE(object.has_value());
            return *object;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Renderer> m_Renderer;
        Quasar::Scope<Quasar::OcclusionCulling> m_Culling;
        Quasar::Scope<Quasar::Mesh> m_Quad;
    };

    struct Command
    {
        std::uint32_t IndexCount = 0;
        std::uint32_t InstanceCount = 0;
        std::uint32_t FirstIndex = 0;
        std::uint32_t BaseVertex = 0;
        std::uint32_t FirstInstance = 0;
    };

    Command ReadCommand(const Quasar::IndirectInstances& instances)
    {
        REQUIRE(instances.Commands != nullptr);
        const std::vector<std::byte> bytes = instances.Commands->Read();
        Command command;
        REQUIRE(bytes.size() >= (std::size_t{instances.Command} + 1) * sizeof(Command));
        std::memcpy(&command, std::span(bytes).subspan(std::size_t{instances.Command} * sizeof(Command)).data(), sizeof(Command));
        return command;
    }

    glm::vec3 ReadTranslation(const Quasar::IndirectInstances& instances, std::uint32_t index)
    {
        constexpr std::size_t objectSize = 112;
        REQUIRE(instances.Objects != nullptr);
        const std::vector<std::byte> bytes = instances.Objects->Read();
        glm::mat4 model(1.0f);
        REQUIRE(bytes.size() >= (std::size_t{index} + 1) * objectSize);
        std::memcpy(&model, std::span(bytes).subspan(std::size_t{index} * objectSize).data(), sizeof(model));
        return glm::vec3(model[3]);
    }

    float GetDepthAt(const Quasar::Camera& camera, float distance)
    {
        const glm::vec4 clip = camera.GetViewProjection() * glm::vec4(0.0f, 0.0f, -distance, 1.0f);
        return clip.z / clip.w;
    }
}

TEST_CASE("Each pixel of the depth pyramid holds the farthest depth of the pixels that it covers, from half the size of the depth to 1 pixel")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    constexpr int width = 13;
    constexpr int height = 7;
    const Quasar::Scope<Quasar::Framebuffer> depth =
        context.CreateFramebuffer({.Width = width, .Height = height, .Attachments = {Quasar::FramebufferFormat::Depth32F}});
    const Quasar::Scope<Quasar::Shader> shader = TestHelpers::CreateShader(context, DepthShader, "Depth");
    const Quasar::Scope<Quasar::Pipeline> pipeline =
        context.CreatePipeline({.Shader = shader.get(), .Compare = Quasar::DepthCompare::Always, .Culling = Quasar::CullMode::None});
    const Quasar::Scope<Quasar::VertexArray> triangle = context.CreateVertexArray();
    REQUIRE(depth != nullptr);
    REQUIRE(pipeline != nullptr);
    REQUIRE(triangle != nullptr);
    CHECK(fixture.GetCulling().GetPyramid() == nullptr);
    depth->Bind();
    pipeline->Bind();
    context.Draw(*triangle, 3);
    depth->Unbind();

    fixture.GetCulling().BuildPyramid(*depth);
    const Quasar::Texture2D* pyramid = fixture.GetCulling().GetPyramid();
    REQUIRE(pyramid != nullptr);
    CHECK(pyramid->GetSpecification().Width == width / 2);
    CHECK(pyramid->GetSpecification().Height == height / 2);
    CHECK(pyramid->GetSpecification().Format == Quasar::TextureFormat::R32F);
    REQUIRE(pyramid->GetLevelCount() == 3);

    std::vector<float> expected(GetIndex(0, height, width));
    glm::ivec2 size(width, height);
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            expected[GetIndex(x, y, width)] = GetWrittenDepth(x, y);
        }
    }
    for (std::uint32_t level = 0; level < pyramid->GetLevelCount(); ++level)
    {
        const glm::ivec2 target(std::max(width / 2 >> level, 1), std::max(height / 2 >> level, 1));
        std::vector<float> reduced(GetIndex(0, target.y, target.x));
        for (int y = 0; y < target.y; ++y)
        {
            for (int x = 0; x < target.x; ++x)
            {
                const glm::ivec2 first = (glm::ivec2(x, y) * size) / target;
                const glm::ivec2 last = glm::min(((glm::ivec2(x + 1, y + 1) * size) + target - 1) / target, size) - 1;
                float farthest = 0.0f;
                for (int sourceY = first.y; sourceY <= last.y; ++sourceY)
                {
                    for (int sourceX = first.x; sourceX <= last.x; ++sourceX)
                    {
                        farthest = std::max(farthest, expected[GetIndex(sourceX, sourceY, size.x)]);
                    }
                }
                reduced[GetIndex(x, y, target.x)] = farthest;
            }
        }

        const std::vector<glm::vec4> pixels = pyramid->Read(level);
        REQUIRE(pixels.size() == reduced.size());
        for (std::size_t index = 0; index < pixels.size(); ++index)
        {
            CAPTURE(level);
            CAPTURE(index);
            CHECK(TestHelpers::IsNear(pixels[index].x, reduced[index], 1.0e-6f));
        }
        expected = std::move(reduced);
        size = target;
    }
    CHECK(TestHelpers::IsNear(pyramid->Read(2).front().x, 16.0f / 17.0f, 1.0e-6f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A depth pyramid is built only from a Depth32F attachment of one sample per pixel")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Framebuffer> multisampled =
        context.CreateFramebuffer({.Width = 8, .Height = 8, .Attachments = {Quasar::FramebufferFormat::Depth32F}, .Samples = 4});
    const Quasar::Scope<Quasar::Framebuffer> stencil = context.CreateFramebuffer({.Width = 8, .Height = 8});
    REQUIRE(multisampled != nullptr);
    REQUIRE(stencil != nullptr);

    fixture.GetCulling().BuildPyramid(*multisampled);
    fixture.GetCulling().BuildPyramid(*stencil);
    CHECK(TestHelpers::CountErrors() == 2);
    CHECK(fixture.GetCulling().GetPyramid() == nullptr);
}

TEST_CASE("Occlusion culling keeps the instances in front of the depth or crossing the near plane, and drops the hidden ones")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    Quasar::Camera camera;
    camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 100.0f});
    const Quasar::Scope<Quasar::Framebuffer> depth =
        context.CreateFramebuffer({.Width = 16, .Height = 16, .Attachments = {Quasar::FramebufferFormat::Depth32F}});
    REQUIRE(depth != nullptr);
    depth->ClearDepthStencil(GetDepthAt(camera, 5.0f));
    fixture.GetCulling().BuildPyramid(*depth);

    const std::array<glm::vec2, 3> positions{glm::vec2(-1.0f, -1.0f), glm::vec2(1.0f, -1.0f), glm::vec2(0.0f, 1.0f)};
    constexpr std::array<std::uint32_t, 3> indices{0, 1, 2};
    const Quasar::Scope<Quasar::Mesh> unbounded =
        Quasar::Mesh::Create(context, std::as_bytes(std::span(positions)), Quasar::VertexLayout{{0, Quasar::VertexAttributeType::Vec2}}, indices);
    REQUIRE(unbounded != nullptr);
    REQUIRE_FALSE(unbounded->GetBounds().has_value());

    const glm::mat4 standing = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Quasar::PlacedObject mixed = fixture.Place(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -3.0f}));
    fixture.Place(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -8.0f}));
    fixture.Place(glm::translate(glm::mat4(1.0f), {0.5f, 0.0f, -4.0f}));
    const Quasar::PlacedObject crossing = fixture.Place(standing);
    const Quasar::PlacedObject hidden = fixture.Place(glm::translate(glm::mat4(1.0f), {1.0f, 1.0f, -6.0f}));
    const Quasar::PlacedObject far = fixture.Place(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -50.0f}));
    const std::array<Quasar::OcclusionGroup, 4> groups{Quasar::OcclusionGroup{.Mesh = &fixture.GetQuad(), .First = mixed, .Count = 3},
                                                       Quasar::OcclusionGroup{.Mesh = &fixture.GetQuad(), .First = crossing, .Count = 1},
                                                       Quasar::OcclusionGroup{.Mesh = &fixture.GetQuad(), .First = hidden, .Count = 1},
                                                       Quasar::OcclusionGroup{.Mesh = unbounded.get(), .First = far, .Count = 1}};
    fixture.GetCulling().Cull(fixture.GetRenderer(), camera.GetViewProjection(), groups);

    const Quasar::IndirectInstances kept = fixture.GetCulling().GetInstances(0);
    const Command command = ReadCommand(kept);
    CHECK(command.IndexCount == fixture.GetQuad().GetVertexArray().GetIndexBuffer()->GetCount());
    CHECK(command.InstanceCount == 2);
    CHECK(command.FirstIndex == 0);
    CHECK(command.BaseVertex == 0);
    CHECK(command.FirstInstance == mixed.Index);
    CHECK(kept.First.Index == mixed.Index);
    CHECK(kept.Count == 3);
    std::array<glm::vec3, 2> translations{ReadTranslation(kept, mixed.Index), ReadTranslation(kept, mixed.Index + 1)};
    std::ranges::sort(translations, [](const glm::vec3& first, const glm::vec3& second) { return first.x < second.x; });
    CHECK(TestHelpers::IsNear(translations[0], {0.0f, 0.0f, -3.0f}));
    CHECK(TestHelpers::IsNear(translations[1], {0.5f, 0.0f, -4.0f}));
    CHECK(ReadCommand(fixture.GetCulling().GetInstances(1)).InstanceCount == 1);
    CHECK(ReadCommand(fixture.GetCulling().GetInstances(2)).InstanceCount == 0);
    const Command unboundedCommand = ReadCommand(fixture.GetCulling().GetInstances(3));
    CHECK(unboundedCommand.InstanceCount == 1);
    CHECK(unboundedCommand.IndexCount == 3);
    CHECK(TestHelpers::IsNear(ReadTranslation(kept, far.Index), {0.0f, 0.0f, -50.0f}));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Without a pyramid, occlusion culling keeps all the instances, and a group of another frame or index keeps none")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::PlacedObject old = fixture.Place(glm::mat4(1.0f));
    context.EndFrame();
    const Quasar::PlacedObject first = fixture.Place(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -3.0f}));
    fixture.Place(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -90.0f}));
    const std::array<Quasar::OcclusionGroup, 2> groups{Quasar::OcclusionGroup{.Mesh = &fixture.GetQuad(), .First = first, .Count = 2},
                                                       Quasar::OcclusionGroup{.Mesh = &fixture.GetQuad(), .First = old, .Count = 1}};

    fixture.GetCulling().Cull(fixture.GetRenderer(), Quasar::Camera().GetViewProjection(), groups);
    CHECK(TestHelpers::CountErrors() == 2);
    CHECK(ReadCommand(fixture.GetCulling().GetInstances(0)).InstanceCount == 2);
    CHECK(ReadCommand(fixture.GetCulling().GetInstances(1)).InstanceCount == 0);

    const Quasar::IndirectInstances none = fixture.GetCulling().GetInstances(2);
    CHECK(none.Objects == nullptr);
    CHECK(none.Commands == nullptr);
    CHECK(TestHelpers::CountErrors() == 3);
}
