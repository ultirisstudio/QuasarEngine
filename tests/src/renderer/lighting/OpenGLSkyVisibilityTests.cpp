#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/SkyVisibility.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec4.hpp>

#include <cstddef>
#include <vector>

TEST_CASE("The depth seen from above becomes the heights of the highest surfaces, with levels that keep the highest of four")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    const Quasar::Scope<Quasar::SkyVisibility> sky = Quasar::SkyVisibility::Create(*window->GetGraphicsContext());
    REQUIRE(sky != nullptr);
    CHECK(sky->GetResult().Heights == nullptr);

    const Quasar::SkyVisibilityCamera camera = Quasar::ComputeSkyVisibilityCamera({}, {.Resolution = 8, .Distance = 4.0f, .Height = 10.0f});
    Quasar::Framebuffer& depth = sky->BeginDepth(camera);
    CHECK(depth.GetSpecification().Width == 8);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 1, 1);
    depth.ClearDepthStencil(0.25f);
    glDisable(GL_SCISSOR_TEST);
    sky->Build(camera);

    const Quasar::SceneSkyVisibility& result = sky->GetResult();
    REQUIRE(result.Heights != nullptr);
    CHECK(result.TexelSize == doctest::Approx(1.0));
    CHECK(TestHelpers::IsNear(result.ViewProjection, camera.View.GetViewProjection()));
    REQUIRE(result.Heights->GetLevelCount() == 4);
    for (std::uint32_t level = 0; level < 4; ++level)
    {
        CAPTURE(level);
        const std::vector<glm::vec4> heights = result.Heights->Read(level);
        REQUIRE(!heights.empty());
        CHECK(heights.front().x == doctest::Approx(5.0));
        if (heights.size() > 1)
        {
            CHECK(heights.back().x == doctest::Approx(-10.0));
        }
    }

    const Quasar::SkyVisibilityCamera larger = Quasar::ComputeSkyVisibilityCamera({}, {.Resolution = 16, .Distance = 4.0f, .Height = 10.0f});
    sky->BeginDepth(larger);
    sky->Build(larger);
    REQUIRE(sky->GetResult().Heights != nullptr);
    CHECK(sky->GetResult().Heights->GetSpecification().Width == 16);
    CHECK(sky->GetResult().Heights->Read(0).front().x == doctest::Approx(-10.0));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
