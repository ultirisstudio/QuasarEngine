#include "helpers/HeadlessImGui.h"
#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/imgui/GraphicsSettings.h>
#include <quasar/imgui/PerformanceMonitor.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/time/Timestep.h>

#include <doctest/doctest.h>

#include <imgui.h>

#include <cstddef>

using Quasar::PerformanceMonitor;
using TestHelpers::IsNear;

TEST_CASE("A performance monitor keeps the last frame times, without the first frame that loads the application")
{
    PerformanceMonitor monitor;
    CHECK(monitor.GetFrameTimes().Average == 0.0f);

    for (const float seconds : {1.0f, 0.010f, 0.020f, 0.030f})
    {
        monitor.Record(Quasar::Timestep(seconds));
    }
    CHECK(IsNear(monitor.GetFrameTimes().Average, 20.0f));
    CHECK(IsNear(monitor.GetFrameTimes().Fastest, 10.0f));
    CHECK(IsNear(monitor.GetFrameTimes().Slowest, 30.0f));

    for (std::size_t frame = 0; frame < PerformanceMonitor::HistorySize; ++frame)
    {
        monitor.Record(Quasar::Timestep(0.005f));
    }
    CHECK(IsNear(monitor.GetFrameTimes().Average, 5.0f));
    CHECK(IsNear(monitor.GetFrameTimes().Slowest, 5.0f));
}

TEST_CASE("The performance monitor and the graphics settings draw in an ImGui window without changing the settings")
{
    const TestHelpers::ScopedLog log;
    const Quasar::Scope<Quasar::Window> window = TestHelpers::CreateWindowWithContext();
    REQUIRE(window != nullptr);
    const Quasar::Scope<Quasar::Renderer> renderer = Quasar::Renderer::Create(*window->GetGraphicsContext());
    REQUIRE(renderer != nullptr);
    const Quasar::PipelineLibrary pipelines(*window->GetGraphicsContext());
    Quasar::AssetManager assets(*window->GetGraphicsContext(), pipelines);
    const Quasar::Scope<Quasar::SceneRenderer> sceneRenderer = Quasar::SceneRenderer::Create(*renderer, assets, {.Exposure = 2.0f});
    REQUIRE(sceneRenderer != nullptr);
    window->GetGraphicsContext()->GetProfiler().SetEnabled(true);
    PerformanceMonitor monitor;
    monitor.Record(Quasar::Timestep(0.016f));
    monitor.Record(Quasar::Timestep(0.016f));

    const TestHelpers::HeadlessImGui imgui(
        [&]
        {
            ImGui::Begin("Performance");
            monitor.Draw(*window, sceneRenderer.get());
            ImGui::End();
            ImGui::Begin("Graphics");
            Quasar::DrawGraphicsSettings(*window, sceneRenderer.get());
            Quasar::DrawGraphicsSettings(*window, nullptr);
            ImGui::End();
        });
    imgui.Frame();

    CHECK(sceneRenderer->GetSettings().Exposure == 2.0f);
    CHECK_FALSE(window->IsFullscreen());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
