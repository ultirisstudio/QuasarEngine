#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>

#include <doctest/doctest.h>

#include <optional>

TEST_CASE("An engine shader is read and created from its name, and a missing one is refused")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    Quasar::GraphicsContext& context = *window->GetGraphicsContext();

    const std::optional<Quasar::ShaderSpecification> specification = Quasar::ReadEngineShader("Skybox");
    REQUIRE(specification.has_value());
    CHECK(specification->Name == "Skybox");
    const Quasar::Scope<Quasar::Shader> shader = Quasar::LoadEngineShader(context, "EnvironmentBRDF");
    REQUIRE(shader != nullptr);
    CHECK(shader->IsCompute());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    CHECK_FALSE(Quasar::ReadEngineShader("Missing").has_value());
    CHECK(Quasar::LoadEngineShader(context, "Missing") == nullptr);
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
