#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/RenderStatistics.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace
{
    constexpr std::string_view InstanceShader = R"(
#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;
layout(location = 0) flat out int v_Value;

void main()
{
    v_Value = (gl_BaseInstanceARB * 100) + gl_InstanceID;
    gl_Position = vec4((a_Position.x * 0.5) - 0.75 + (0.5 * float(gl_InstanceID)), a_Position.y * 2.0, 0.0, 1.0);
}

#type fragment
#version 450 core
layout(location = 0) flat in int v_Value;
layout(location = 0) out int o_Value;

void main()
{
    o_Value = v_Value;
}
)";
}

TEST_CASE("DrawInstances draws each instance of a mesh with its number, from the first instance")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    const Quasar::Scope<Quasar::Shader> shader = TestHelpers::CreateShader(context, InstanceShader, "Instance");
    const Quasar::Scope<Quasar::Pipeline> pipeline = context.CreatePipeline({.Shader = shader.get(), .DepthTest = false, .Culling = Quasar::CullMode::None});
    const Quasar::Scope<Quasar::Mesh> quad = Quasar::Mesh::Create(context, Quasar::Primitives::CreateQuad());
    const Quasar::Scope<Quasar::Framebuffer> target =
        context.CreateFramebuffer({.Width = 4, .Height = 1, .Attachments = {Quasar::FramebufferFormat::RedInteger}});
    REQUIRE(pipeline != nullptr);
    REQUIRE(quad != nullptr);
    REQUIRE(target != nullptr);
    target->ClearInteger(0, -1);
    context.EndFrame();

    target->Bind();
    pipeline->Bind();
    context.DrawInstances(quad->GetVertexArray(), 3, 5);
    context.DrawInstances(quad->GetVertexArray(), 0, 9);
    target->Unbind();
    context.EndFrame();

    CHECK(target->ReadInteger(0, 0, 0) == 500);
    CHECK(target->ReadInteger(0, 1, 0) == 501);
    CHECK(target->ReadInteger(0, 2, 0) == 502);
    CHECK(target->ReadInteger(0, 3, 0) == -1);
    CHECK(context.GetFrameStatistics().Draws == 1);
    CHECK(context.GetFrameStatistics().Triangles == 6);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("DrawInstancesIndirect draws the instances of the command that a compute shader wrote, bound at another binding")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    const Quasar::Scope<Quasar::Shader> shader = TestHelpers::CreateShader(context, InstanceShader, "Instance");
    const Quasar::Scope<Quasar::Shader> write = TestHelpers::CreateShader(context, R"(
#type compute
#version 450 core
layout(local_size_x = 1) in;
layout(std430, binding = 6) writeonly buffer Commands
{
    uint u_Commands[];
};
uniform int u_IndexCount;

void main()
{
    u_Commands[5] = uint(u_IndexCount);
    u_Commands[6] = 2u;
    u_Commands[7] = 0u;
    u_Commands[8] = 0u;
    u_Commands[9] = 7u;
}
)",
                                                                          "Write");
    const Quasar::Scope<Quasar::Pipeline> pipeline = context.CreatePipeline({.Shader = shader.get(), .DepthTest = false, .Culling = Quasar::CullMode::None});
    const Quasar::Scope<Quasar::Mesh> quad = Quasar::Mesh::Create(context, Quasar::Primitives::CreateQuad());
    const Quasar::Scope<Quasar::Framebuffer> target =
        context.CreateFramebuffer({.Width = 4, .Height = 1, .Attachments = {Quasar::FramebufferFormat::RedInteger}});
    const Quasar::Scope<Quasar::StorageBuffer> commands = context.CreateStorageBuffer(std::size_t{10} * sizeof(std::uint32_t), 5);
    REQUIRE(write != nullptr);
    REQUIRE(pipeline != nullptr);
    REQUIRE(quad != nullptr);
    REQUIRE(target != nullptr);
    REQUIRE(commands != nullptr);
    target->ClearInteger(0, -1);
    context.EndFrame();

    commands->BindTo(6);
    write->SetInt("u_IndexCount", static_cast<int>(quad->GetVertexArray().GetIndexBuffer()->GetCount()));
    context.DispatchCompute(*write, {1, 1, 1});
    target->Bind();
    pipeline->Bind();
    context.DrawInstancesIndirect(quad->GetVertexArray(), *commands, 0, 3);
    context.DrawInstancesIndirect(quad->GetVertexArray(), *commands, 1, 4);
    target->Unbind();
    context.EndFrame();

    CHECK(target->ReadInteger(0, 0, 0) == 700);
    CHECK(target->ReadInteger(0, 1, 0) == 701);
    CHECK(target->ReadInteger(0, 2, 0) == -1);
    CHECK(context.GetFrameStatistics().Draws == 2);
    CHECK(context.GetFrameStatistics().Triangles == 2 * (3 + 4));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog refused;
    GLint bindings = 0;
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &bindings);
    commands->BindTo(static_cast<std::uint32_t>(bindings));
    context.DrawInstancesIndirect(quad->GetVertexArray(), *commands, 2, 1);
    CHECK(TestHelpers::CountErrors() == 2);
    CHECK(glGetError() == GL_NO_ERROR);
}
