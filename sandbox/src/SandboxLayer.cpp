#include "SandboxLayer.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/asset/Model.h>
#include <quasar/core/Application.h>
#include <quasar/events/Event.h>
#include <quasar/events/EventDispatcher.h>
#include <quasar/events/KeyEvent.h>
#include <quasar/events/MouseEvent.h>
#include <quasar/events/WindowEvent.h>
#include <quasar/imgui/GraphicsSettings.h>
#include <quasar/input/GamepadCodes.h>
#include <quasar/input/Input.h>
#include <quasar/input/KeyCodes.h>
#include <quasar/input/MouseCodes.h>
#include <quasar/io/EngineResources.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/effects/Bloom.h>
#include <quasar/renderer/effects/PostProcessing.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/Panorama.h>
#include <quasar/scene/ModelEntities.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/scene/components/CameraComponent.h>
#include <quasar/scene/components/DirectionalLightComponent.h>
#include <quasar/scene/components/FogComponent.h>
#include <quasar/scene/components/IrradianceVolumeComponent.h>
#include <quasar/scene/components/ReflectionProbeComponent.h>
#include <quasar/scene/components/SkyboxComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Quasar::Sandbox
{
    namespace
    {
        constexpr glm::vec3 SkyColor{0.45f, 0.62f, 0.85f};
        constexpr float SkyIntensity = 0.25f;
        constexpr float FogDensity = 0.05f;
        constexpr float FogFalloff = 0.15f;
        constexpr glm::vec3 ProbesPosition{0.0f, 6.0f, 0.0f};
        constexpr glm::vec3 ProbesSize{40.0f, 12.0f, 40.0f};
        constexpr float StickLookSpeed = 1500.0f;
        constexpr GamepadId Gamepad{0};
        constexpr glm::vec3 CameraStart{-24.0f, 24.0f, 32.0f};
        constexpr float CameraStartYaw = -37.0f;
        constexpr float CameraStartPitch = -20.0f;
        constexpr std::string_view SkyFile = "skyboxes/Sky.hdr";
        constexpr std::string_view ModelsFolder = "models";
        constexpr std::string_view ReferenceViewsOption = "--reference-views";

        std::string FormatVector(std::string_view name, glm::vec3 vector)
        {
            return fmt::format("{} {:.2f}, {:.2f}, {:.2f}", name, vector.x, vector.y, vector.z);
        }
    }

    SandboxLayer::SandboxLayer() : Layer("Sandbox") {}

    void SandboxLayer::OnAttach()
    {
        const Window& window = Application::Get().GetWindow();
        m_Ready = CreateScene();
        if (!m_Ready)
        {
            QUASAR_ERROR("The sandbox scene cannot be created");
        }
        m_Scene.SetViewportSize(window.GetWidth(), window.GetHeight());

        if (SceneRenderer* renderer = Application::Get().GetSceneRenderer(); renderer != nullptr)
        {
            SceneRendererSettings settings{.Background = SkyColor};
            settings.Shadows.Distance = 60.0f;
            renderer->SetSettings(settings);
            renderer->GetPostProcessing().Add(Bloom::Create(*window.GetGraphicsContext()));
            const std::vector<std::string>& arguments = Application::Get().GetSpecification().Arguments;
            if (const auto option = std::ranges::find(arguments, ReferenceViewsOption); m_Ready && option != arguments.end())
            {
                const auto folder = std::next(option);
                m_ReferenceViews.Start(*m_Assets, m_SkyMap, renderer->GetSettings(), PathFromUtf8(folder != arguments.end() ? *folder : "references"), true);
            }
        }
        if (GraphicsContext* context = window.GetGraphicsContext(); context != nullptr)
        {
            context->GetProfiler().SetEnabled(true);
        }
    }

    void SandboxLayer::OnDetach()
    {
        SetLooking(false);
        if (GraphicsContext* context = Application::Get().GetWindow().GetGraphicsContext(); context != nullptr)
        {
            context->GetProfiler().SetEnabled(false);
        }
    }

    void SandboxLayer::OnUpdate(Timestep timestep)
    {
        m_Performance.Record(timestep);

        if (m_Looking && !Input::IsMouseButtonPressed(MouseButton::Right))
        {
            SetLooking(false);
        }

        FlyCameraInput input{.Move = {Input::GetKeyAxis(Key::A, Key::D), Input::GetKeyAxis(Key::LeftControl, Key::Space), Input::GetKeyAxis(Key::S, Key::W)},
                             .Fast = Input::IsKeyPressed(Key::LeftShift)};
        if (m_Looking)
        {
            input.Look = Input::GetMouseDelta();
        }
        if (Input::IsGamepadConnected(Gamepad))
        {
            const auto axis = [](GamepadAxis value) { return Input::GetGamepadAxis(Gamepad, value); };
            input.Move += glm::vec3(axis(GamepadAxis::LeftX), axis(GamepadAxis::RightTrigger) - axis(GamepadAxis::LeftTrigger), -axis(GamepadAxis::LeftY));
            input.Look += glm::vec2(axis(GamepadAxis::RightX), axis(GamepadAxis::RightY)) * StickLookSpeed * timestep.GetSeconds();
            input.Fast = input.Fast || Input::IsGamepadButtonPressed(Gamepad, GamepadButton::LeftThumb);
        }
        if (m_Camera.IsValid())
        {
            m_CameraController.Update(timestep, input, m_Camera.Get<TransformComponent>());
        }

        if (m_Ready)
        {
            m_TestScene.Update(timestep);
        }
    }

    void SandboxLayer::OnRender()
    {
        SceneRenderer* renderer = Application::Get().GetSceneRenderer();
        if (m_Ready && renderer != nullptr)
        {
            renderer->Render(m_Scene);
        }
        m_ReferenceViews.Update();
    }

    void SandboxLayer::OnImGuiRender()
    {
        Window& window = Application::Get().GetWindow();
        SceneRenderer* renderer = Application::Get().GetSceneRenderer();
        ImGui::SetNextWindowPos({10.0f, 10.0f}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Performance", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            m_Performance.Draw(window, renderer);
        }
        ImGui::End();
        DrawScenePanel();
        if (m_Assets != nullptr)
        {
            m_EntitiesPanel.Draw(m_Scene, *m_Assets);
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImGuiCond placement = ImGui::GetFrameCount() < 3 ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
        ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - 10.0f, viewport->WorkPos.y + 10.0f}, placement, {1.0f, 0.0f});
        if (ImGui::Begin("Graphics", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            DrawGraphicsSettings(window, renderer);
        }
        ImGui::End();
    }

    void SandboxLayer::DrawScenePanel()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImGuiCond placement = ImGui::GetFrameCount() < 3 ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
        ImGui::SetNextWindowPos({viewport->WorkPos.x + (viewport->WorkSize.x * 0.5f), viewport->WorkPos.y + viewport->WorkSize.y - 10.0f}, placement,
                                {0.5f, 1.0f});
        if (ImGui::Begin("Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (m_Ready)
            {
                m_TestScene.DrawOptions();
                DrawModelOptions();
                DrawSkyOptions();
                DrawSunOptions();
                DrawFogOptions();
                DrawProbeOptions();
                if (const SceneRenderer* renderer = Application::Get().GetSceneRenderer(); renderer != nullptr)
                {
                    m_ReferenceViews.DrawOptions(*m_Assets, m_SkyMap, renderer->GetSettings());
                }
            }
            ImGui::SeparatorText("Camera");
            if (m_Camera.IsValid())
            {
                const TransformComponent& camera = m_Camera.Get<TransformComponent>();
                ImGui::TextUnformatted(FormatVector("Position", camera.Position).c_str());
                ImGui::TextUnformatted(FormatVector("Direction", camera.GetForward()).c_str());
            }
        }
        ImGui::End();
    }

    void SandboxLayer::DrawModelOptions()
    {
        ImGui::SeparatorText("Models");
        ImGui::InputText("File", &m_ModelFile);
        ImGui::SameLine();
        if (ImGui::Button("Load"))
        {
            LoadModel();
        }
        if (ImGui::BeginCombo("Found", "Model files of the sandbox"))
        {
            if (ImGui::IsWindowAppearing())
            {
                FindModels();
            }
            for (const std::string& file : m_FoundModels)
            {
                if (ImGui::Selectable(file.c_str(), file == m_ModelFile))
                {
                    m_ModelFile = file;
                }
            }
            ImGui::EndCombo();
        }
        if (!m_ModelStatus.empty())
        {
            ImGui::TextUnformatted(m_ModelStatus.c_str());
        }
    }

    void SandboxLayer::DrawSkyOptions()
    {
        ImGui::SeparatorText("Sky");
        const Environment* environment = m_Assets->Get(m_SkyMap);
        if (environment == nullptr || !m_Sky.IsValid())
        {
            ImGui::TextUnformatted("No sky");
            return;
        }
        ImGui::SliderFloat("Sky intensity", &m_Sky.Get<SkyboxComponent>().Intensity, 0.0f, 2.0f, "%.2f");
        if (ImGui::SliderFloat("Sky rotation", &m_SkyRotation, -180.0f, 180.0f, "%.0f deg"))
        {
            m_Sky.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(m_SkyRotation), glm::vec3(0.0f, 1.0f, 0.0f));
            FollowSkySun();
        }
        if (environment->GetSun() && ImGui::Checkbox("Sun of the sky", &m_SunFollowsSky))
        {
            FollowSkySun();
        }
    }

    void SandboxLayer::DrawSunOptions()
    {
        ImGui::SeparatorText("Sun");
        if (!m_Sun.IsValid())
        {
            ImGui::TextUnformatted("No sun");
            return;
        }
        const Environment* environment = m_Assets->Get(m_SkyMap);
        const bool followed = m_SunFollowsSky && environment != nullptr && environment->GetSun();
        ImGui::BeginDisabled(followed);
        const bool azimuthChanged = ImGui::SliderFloat("Azimuth", &m_SunAzimuth, -180.0f, 180.0f, "%.0f deg");
        const bool elevationChanged = ImGui::SliderFloat("Elevation", &m_SunElevation, 0.0f, 90.0f, "%.0f deg");
        ImGui::EndDisabled();
        if (azimuthChanged || elevationChanged)
        {
            UpdateSun();
        }
        ImGui::TextUnformatted(FormatVector("Direction", m_Sun.Get<TransformComponent>().GetForward()).c_str());
        auto& sun = m_Sun.Get<DirectionalLightComponent>();
        ImGui::SliderFloat("Intensity", &sun.Intensity, 0.0f, 4.0f, "%.2f");
        if (environment == nullptr)
        {
            ImGui::SliderFloat("Ambient", &sun.Ambient, 0.0f, 1.0f, "%.2f");
        }
    }

    void SandboxLayer::DrawFogOptions()
    {
        ImGui::SeparatorText("Fog");
        if (!m_Fog.IsValid())
        {
            ImGui::TextUnformatted("No fog");
            return;
        }
        if (bool shown = m_Fog.Has<FogComponent>(); ImGui::Checkbox("Height fog", &shown))
        {
            if (shown)
            {
                m_Fog.Add<FogComponent>(FogComponent{.Density = FogDensity, .Falloff = FogFalloff});
            }
            else
            {
                m_Fog.Remove<FogComponent>();
            }
        }
        if (!m_Fog.Has<FogComponent>())
        {
            return;
        }
        auto& fog = m_Fog.Get<FogComponent>();
        ImGui::SliderFloat("Fog height", &m_Fog.Get<TransformComponent>().Position.y, -10.0f, 40.0f, "%.1f");
        ImGui::SliderFloat("Density", &fog.Density, 0.001f, 1.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Falloff", &fog.Falloff, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Max opacity", &fog.MaxOpacity, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Sun scattering", &fog.SunScattering, 0.0f, 4.0f, "%.2f");
        ImGui::SliderFloat("Anisotropy", &fog.Anisotropy, -0.9f, 0.9f, "%.2f");
        ImGui::ColorEdit3("Fog color", &fog.Color.x);
    }

    void SandboxLayer::DrawProbeOptions()
    {
        ImGui::SeparatorText("Light probes");
        if (!m_Probes.IsValid())
        {
            ImGui::TextUnformatted("No light probes");
            return;
        }
        if (bool shown = m_Probes.Has<IrradianceVolumeComponent>(); ImGui::Checkbox("Irradiance volume", &shown))
        {
            if (shown)
            {
                m_Probes.Add<IrradianceVolumeComponent>();
            }
            else
            {
                m_Probes.Remove<IrradianceVolumeComponent>();
            }
        }
        ImGui::SameLine();
        if (bool shown = m_Probes.Has<ReflectionProbeComponent>(); ImGui::Checkbox("Reflection probe", &shown))
        {
            if (shown)
            {
                m_Probes.Add<ReflectionProbeComponent>();
            }
            else
            {
                m_Probes.Remove<ReflectionProbeComponent>();
            }
        }
        auto& box = m_Probes.Get<TransformComponent>();
        ImGui::DragFloat3("Probes center", &box.Position.x, 0.1f);
        ImGui::DragFloat3("Probes box", &box.Scale.x, 0.1f, 0.1f, 500.0f);
        if (m_Probes.Has<IrradianceVolumeComponent>())
        {
            auto& volume = m_Probes.Get<IrradianceVolumeComponent>();
            glm::ivec3 resolution(volume.Resolution);
            if (ImGui::SliderInt3("Probes per axis", &resolution.x, 1, 16))
            {
                volume.Resolution = glm::uvec3(glm::max(resolution, glm::ivec3(1)));
            }
            auto bounces = static_cast<int>(volume.Bounces);
            if (ImGui::SliderInt("Bounces", &bounces, 1, 4))
            {
                volume.Bounces = static_cast<std::uint32_t>(bounces);
            }
        }
        if (SceneRenderer* renderer = Application::Get().GetSceneRenderer(); renderer != nullptr && ImGui::Button("Bake again"))
        {
            renderer->BakeLightProbes();
        }
    }

    void SandboxLayer::OnEvent(Event& event)
    {
        EventDispatcher dispatcher(event);
        dispatcher.Dispatch<WindowResizeEvent>(
            [this](const WindowResizeEvent& resize)
            {
                m_Scene.SetViewportSize(resize.GetWidth(), resize.GetHeight());
                return false;
            });
        dispatcher.Dispatch<KeyPressedEvent>(
            [](const KeyPressedEvent& pressed)
            {
                if (pressed.GetKey() != Key::F11 || pressed.IsRepeat())
                {
                    return false;
                }
                Window& window = Application::Get().GetWindow();
                window.SetFullscreen(!window.IsFullscreen());
                return true;
            });
        dispatcher.Dispatch<MouseButtonPressedEvent>(
            [this](const MouseButtonPressedEvent& pressed)
            {
                if (pressed.GetButton() != MouseButton::Right)
                {
                    return false;
                }
                SetLooking(true);
                return true;
            });
    }

    bool SandboxLayer::CreateScene()
    {
        m_Assets = Application::Get().GetAssets();
        if (m_Assets == nullptr || !m_Assets->Open(GetResourcesDirectory() / "sandbox"))
        {
            return false;
        }

        m_Camera = m_Scene.CreateEntity("Camera");
        m_Camera.Get<TransformComponent>().Position = CameraStart;
        m_Camera.Add<CameraComponent>().Camera.SetPerspective({.VerticalFov = glm::radians(60.0f), .Near = 0.1f, .Far = 500.0f});
        m_CameraController.SetRotation(CameraStartYaw, CameraStartPitch);

        m_Sun = m_Scene.CreateEntity("Sun");
        m_Sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 0.25f});
        UpdateSun();

        m_SkyMap = m_Assets->ImportEnvironment(PathFromUtf8(SkyFile));
        m_Sky = m_Scene.CreateEntity("Sky");
        m_Sky.Add<SkyboxComponent>(SkyboxComponent{.Map = m_SkyMap, .Intensity = SkyIntensity});
        FollowSkySun();

        m_Fog = m_Scene.CreateEntity("Fog");
        m_Probes = m_Scene.CreateEntity("Light probes");
        m_Probes.Get<TransformComponent>().Position = ProbesPosition;
        m_Probes.Get<TransformComponent>().Scale = ProbesSize;

        const bool created = m_TestScene.Create(m_Scene, *m_Assets);
        m_Assets->Save();
        return created;
    }

    void SandboxLayer::LoadModel()
    {
        const std::filesystem::path file = PathFromUtf8(m_ModelFile);
        const Model* model = m_Assets->Get(m_Assets->ImportModel(file));
        if (model == nullptr)
        {
            m_ModelStatus = fmt::format("Cannot load '{}': see the console", m_ModelFile);
            return;
        }
        CreateModelEntities(m_Scene, *model, PathToUtf8(file.stem()));
        m_Assets->Save();
        m_ModelStatus = fmt::format("Loaded '{}'", m_ModelFile);
    }

    void SandboxLayer::FindModels()
    {
        m_FoundModels.clear();
        const std::filesystem::path folder = m_Assets->GetDirectory() / PathFromUtf8(ModelsFolder);
        std::error_code error;
        for (auto entry = std::filesystem::recursive_directory_iterator(folder, error); !error && entry != std::filesystem::recursive_directory_iterator();
             entry.increment(error))
        {
            if (entry->is_regular_file(error) && AssetManager::CanImportModel(entry->path()))
            {
                m_FoundModels.push_back(PathToUtf8(entry->path().lexically_relative(m_Assets->GetDirectory())));
            }
        }
        std::ranges::sort(m_FoundModels);
    }

    void SandboxLayer::FollowSkySun()
    {
        const Environment* environment = m_Assets->Get(m_SkyMap);
        if (!m_SunFollowsSky || environment == nullptr || !m_Sun.IsValid())
        {
            return;
        }
        const std::optional<PanoramaSun>& sun = environment->GetSun();
        if (!sun)
        {
            return;
        }
        const glm::vec3 toward = glm::angleAxis(glm::radians(m_SkyRotation), glm::vec3(0.0f, 1.0f, 0.0f)) * sun->Direction;
        m_SunAzimuth = glm::degrees(std::atan2(toward.x, toward.z));
        m_SunElevation = glm::degrees(std::asin(std::clamp(toward.y, -1.0f, 1.0f)));
        m_Sun.Get<DirectionalLightComponent>().Color = sun->Color;
        UpdateSun();
    }

    void SandboxLayer::UpdateSun()
    {
        if (m_Sun.IsValid())
        {
            m_Sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(m_SunAzimuth), glm::vec3(0.0f, 1.0f, 0.0f)) *
                                                       glm::angleAxis(glm::radians(-m_SunElevation), glm::vec3(1.0f, 0.0f, 0.0f));
        }
    }

    void SandboxLayer::SetLooking(bool looking)
    {
        if (looking != m_Looking)
        {
            m_Looking = looking;
            Application::Get().GetWindow().SetCursorCaptured(looking);
        }
    }
}
