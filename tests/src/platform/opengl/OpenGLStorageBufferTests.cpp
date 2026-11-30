#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>

#include <doctest/doctest.h>

#include <glad/gl.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    constexpr std::size_t Count = 16;

    constexpr std::string_view WriteShader = R"(
#type compute
#version 450 core
layout(local_size_x = 16) in;
layout(std430, binding = 5) buffer Values
{
    uint u_Values[];
};

void main()
{
    u_Values[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * 2u;
}
)";

    constexpr std::string_view CopyShader = R"(
#type compute
#version 450 core
layout(local_size_x = 16) in;
layout(std430, binding = 5) readonly buffer Values
{
    uint u_Values[];
};
layout(std430, binding = 6) writeonly buffer Copies
{
    uint u_Copies[];
};

void main()
{
    u_Copies[gl_GlobalInvocationID.x] = u_Values[gl_GlobalInvocationID.x] + 1u;
}
)";

    std::vector<std::uint32_t> ToNumbers(const std::vector<std::byte>& bytes)
    {
        std::vector<std::uint32_t> numbers(bytes.size() / sizeof(std::uint32_t));
        std::memcpy(numbers.data(), bytes.data(), numbers.size() * sizeof(std::uint32_t));
        return numbers;
    }
}

TEST_CASE("A storage buffer starts with zeros, and what a compute shader writes into it is seen by the next dispatches and reads")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    const Quasar::Scope<Quasar::StorageBuffer> values = context.CreateStorageBuffer(Count * sizeof(std::uint32_t), 5);
    const Quasar::Scope<Quasar::StorageBuffer> copies = context.CreateStorageBuffer(Count * sizeof(std::uint32_t), 6);
    const Quasar::Scope<Quasar::Shader> write = TestHelpers::CreateShader(context, WriteShader);
    const Quasar::Scope<Quasar::Shader> copy = TestHelpers::CreateShader(context, CopyShader);
    REQUIRE(values != nullptr);
    REQUIRE(copies != nullptr);
    CHECK(values->GetSize() == Count * sizeof(std::uint32_t));
    CHECK(values->GetBinding() == 5);
    CHECK(ToNumbers(values->Read()) == std::vector<std::uint32_t>(Count, 0));

    values->Bind();
    copies->Bind();
    context.DispatchCompute(*write, {1, 1, 1});
    context.DispatchCompute(*copy, {1, 1, 1});

    const std::vector<std::uint32_t> written = ToNumbers(values->Read());
    const std::vector<std::uint32_t> copied = ToNumbers(copies->Read());
    for (std::size_t index = 0; index < Count; ++index)
    {
        CAPTURE(index);
        CHECK(written.at(index) == index * 2);
        CHECK(copied.at(index) == (index * 2) + 1);
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A storage buffer is refused when empty, larger than OpenGL allows or for a binding that OpenGL does not have")
{
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();
    GLint64 largest = 0;
    glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &largest);
    GLint bindings = 0;
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &bindings);

    for (const auto& [size, binding] :
         std::vector<std::pair<std::size_t, std::uint32_t>>{{0, 0}, {static_cast<std::size_t>(largest) + 1, 0}, {16, static_cast<std::uint32_t>(bindings)}})
    {
        const TestHelpers::ScopedLog log;
        CAPTURE(size);
        CAPTURE(binding);
        CHECK(context.CreateStorageBuffer(size, binding) == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}
