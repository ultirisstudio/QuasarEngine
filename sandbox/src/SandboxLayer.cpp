#include "SandboxLayer.h"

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
#include <quasar/log/Log.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/effects/Bloom.h>
#include <quasar/renderer/effects/PostProcessing.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/material/PbrTextureFiles.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/scene/ModelEntities.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/scene/components/CameraComponent.h>
#include <quasar/scene/components/DirectionalLightComponent.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/PointLightComponent.h>
#include <quasar/scene/components/SkyboxComponent.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <imgui.h>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

namespace Quasar::Sandbox
{
    namespace
    {
        constexpr glm::vec3 SkyColor{0.45f, 0.62f, 0.85f};
        constexpr float StickLookSpeed = 1500.0f;
        constexpr GamepadId Gamepad{0};
        constexpr std::array<std::size_t, 6> CubeSides{5, 10, 15, 20, 25, 30};
        constexpr float GroundMargin = 10.0f;
        constexpr float GroundTileSize = 2.0f;
        constexpr float BulbSize = 0.25f;
        constexpr float BulbBrightness = 3.0f;
        constexpr float LightIntensity = 6.0f;
        constexpr std::size_t GapsPerLight = 5;
        constexpr std::size_t MaxLightsPerSide = 3;
        constexpr std::array<glm::vec3, 6> LightColors{glm::vec3(1.0f, 0.6f, 0.3f), glm::vec3(0.3f, 0.5f, 1.0f), glm::vec3(0.4f, 1.0f, 0.4f),
                                                       glm::vec3(1.0f, 0.3f, 0.8f), glm::vec3(1.0f, 0.9f, 0.3f), glm::vec3(0.3f, 1.0f, 1.0f)};

        static_assert(MaxLightsPerSide * MaxLightsPerSide * MaxLightsPerSide <= MaxPointLights);

        constexpr std::array<std::string_view, 4> ModelExtensions{".gltf", ".glb", ".fbx", ".obj"};
        constexpr glm::vec3 ModelPosition{-20.0f, 0.0f, 0.0f};

        constexpr glm::vec3 CameraStart{-24.0f, 24.0f, 32.0f};
        constexpr float CameraStartYaw = -37.0f;
        constexpr float CameraStartPitch = -20.0f;

        constexpr SandboxMaterial GroundMaterial{.Name = "Ground", .TestTexture = "test3.png"};
        constexpr std::array<SandboxMaterial, 4> ObjectMaterials{{{.Name = "Bricks", .TestTexture = "test.png"},
                                                                  {.Name = "Metal", .TestTexture = "test2.png"},
                                                                  {.Name = "Wood", .TestTexture = "test.png"},
                                                                  {.Name = "Tiles", .TestTexture = "test2.png"}}};

        struct SpinComponent
        {
            float Speed = 0.0f;
        };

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

        m_Scene.ForEach<TransformComponent, SpinComponent>(
            [timestep](Entity /*entity*/, TransformComponent& transform, const SpinComponent& spin)
            { transform.Rotation = glm::angleAxis(spin.Speed * timestep.GetSeconds(), glm::vec3(0.0f, 1.0f, 0.0f)) * transform.Rotation; });
    }

    void SandboxLayer::OnRender()
    {
        SceneRenderer* renderer = Application::Get().GetSceneRenderer();
        if (m_Ready && renderer != nullptr)
        {
            renderer->Render(m_Scene);
        }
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
            DrawCubeOptions();
            DrawSkyOptions();
            DrawSunOptions();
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

    void SandboxLayer::DrawCubeOptions()
    {
        ImGui::SeparatorText("Cube of objects");
        const std::string label = fmt::format("{0}x{0}x{0}", CubeSides.at(static_cast<std::size_t>(m_CubeSize)));
        bool rebuild = false;
        if (ImGui::BeginCombo("Size", label.c_str()))
        {
            for (std::size_t index = 0; index < CubeSides.size(); ++index)
            {
                const std::size_t side = CubeSides.at(index);
                const bool selected = static_cast<std::size_t>(m_CubeSize) == index;
                if (ImGui::Selectable(fmt::format("{0}x{0}x{0} ({1} objects)", side, side * side * side).c_str(), selected))
                {
                    m_CubeSize = static_cast<int>(index);
                    rebuild = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("Spacing", &m_Spacing, 1.5f, 4.0f, "%.1f");
        rebuild = ImGui::IsItemDeactivatedAfterEdit() || rebuild;
        rebuild = ImGui::Checkbox("Spin the objects", &m_Spin) || rebuild;
        if (rebuild)
        {
            BuildCube();
        }
        ImGui::TextUnformatted(fmt::format("{} point lights, {} entities", m_LightCount, m_Scene.GetEntityCount()).c_str());
    }

    void SandboxLayer::DrawSkyOptions()
    {
        ImGui::SeparatorText("Sky");
        if (m_Assets == nullptr || m_Assets->Get(m_SkyMap) == nullptr || !m_Sky.IsValid())
        {
            ImGui::TextUnformatted("No sky: add resources/sandbox/skyboxes/Sky.hdr");
            return;
        }
        ImGui::SliderFloat("Sky intensity", &m_Sky.Get<SkyboxComponent>().Intensity, 0.0f, 4.0f, "%.2f");
        if (ImGui::SliderFloat("Sky rotation", &m_SkyRotation, -180.0f, 180.0f, "%.0f deg"))
        {
            m_Sky.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(m_SkyRotation), glm::vec3(0.0f, 1.0f, 0.0f));
        }
    }

    void SandboxLayer::DrawSunOptions()
    {
        ImGui::SeparatorText("Sun");
        const bool azimuthChanged = ImGui::SliderFloat("Azimuth", &m_SunAzimuth, -180.0f, 180.0f, "%.0f deg");
        const bool elevationChanged = ImGui::SliderFloat("Elevation", &m_SunElevation, 0.0f, 90.0f, "%.0f deg");
        if (azimuthChanged || elevationChanged)
        {
            UpdateSun();
        }
        if (m_Sun.IsValid())
        {
            ImGui::TextUnformatted(FormatVector("Direction", m_Sun.Get<TransformComponent>().GetForward()).c_str());
            auto& sun = m_Sun.Get<DirectionalLightComponent>();
            ImGui::SliderFloat("Intensity", &sun.Intensity, 0.0f, 2.0f, "%.2f");
            if (m_Assets == nullptr || m_Assets->Get(m_SkyMap) == nullptr)
            {
                ImGui::SliderFloat("Ambient", &sun.Ambient, 0.0f, 1.0f, "%.2f");
            }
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
        Application& application = Application::Get();
        GraphicsContext* context = application.GetWindow().GetGraphicsContext();
        m_Assets = application.GetAssets();
        if (context == nullptr || m_Assets == nullptr)
        {
            return false;
        }
        m_Assets->Open(GetResourcesDirectory() / "sandbox");

        if (!CreateMaterials())
        {
            return false;
        }

        m_Ground = m_Scene.CreateEntity("Ground");
        m_Ground.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        m_Ground.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::QuadMesh, .Material = m_GroundMaterial});

        m_Sun = m_Scene.CreateEntity("Sun");
        m_Sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 0.25f});
        UpdateSun();

        const std::filesystem::path skyFile = std::filesystem::path("skyboxes") / "Sky.hdr";
        std::error_code error;
        if (std::filesystem::is_regular_file(m_Assets->GetDirectory() / skyFile, error))
        {
            m_SkyMap = m_Assets->ImportEnvironment(skyFile);
        }
        else
        {
            QUASAR_WARN("The sandbox has no sky until a panorama is in '{}'", (m_Assets->GetDirectory() / skyFile).generic_string());
        }
        m_Sky = m_Scene.CreateEntity("Sky");
        m_Sky.Add<SkyboxComponent>(SkyboxComponent{.Map = m_SkyMap});

        m_Camera = m_Scene.CreateEntity("Camera");
        m_Camera.Get<TransformComponent>().Position = CameraStart;
        m_Camera.Add<CameraComponent>().Camera.SetPerspective({.VerticalFov = glm::radians(60.0f), .Near = 0.1f, .Far = 500.0f});
        m_CameraController.SetRotation(CameraStartYaw, CameraStartPitch);

        BuildCube();
        PlaceModel();
        m_Assets->Save();
        return true;
    }

    bool SandboxLayer::CreateMaterials()
    {
        m_GroundMaterial = ImportPbrMaterial(GroundMaterial);
        for (std::size_t index = 0; index < m_ObjectMaterials.size(); ++index)
        {
            m_ObjectMaterials.at(index) = ImportPbrMaterial(ObjectMaterials.at(index));
        }
        for (const glm::vec3& color : LightColors)
        {
            m_BulbMaterials.push_back(
                m_Assets->CreateMaterial({.Pipeline = std::string(PipelineLibrary::Unlit), .Values = {{"Color", glm::vec4(color * BulbBrightness, 1.0f)}}}));
        }
        const auto created = [](AssetHandle<Material> material) { return material.IsValid(); };
        return m_GroundMaterial.IsValid() && std::ranges::all_of(m_ObjectMaterials, created) && std::ranges::all_of(m_BulbMaterials, created);
    }

    AssetHandle<Material> SandboxLayer::ImportPbrMaterial(const SandboxMaterial& description)
    {
        const std::filesystem::path folder = std::filesystem::path("materials") / description.Name;
        std::error_code error;
        if (std::filesystem::is_directory(m_Assets->GetDirectory() / folder, error) &&
            !PbrTextureFiles::FromFolder(m_Assets->GetDirectory() / folder).IsEmpty())
        {
            return m_Assets->ImportPbrMaterial(folder);
        }
        QUASAR_WARN("The sandbox draws the material '{}' with a test texture, until its maps are in '{}'", description.Name,
                    (m_Assets->GetDirectory() / folder).generic_string());
        const AssetHandle<Texture2D> texture = m_Assets->ImportTexture(std::filesystem::path("textures") / description.TestTexture);
        return m_Assets->CreateMaterial({.Textures = {{"Texture", texture}}});
    }

    Entity SandboxLayer::AddObject(std::string name, AssetHandle<Mesh> mesh, AssetHandle<Material> material, const TransformComponent& transform)
    {
        Entity entity = m_Scene.CreateEntity(std::move(name));
        entity.Get<TransformComponent>() = transform;
        entity.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = mesh, .Material = material});
        m_CubeEntities.push_back(entity);
        return entity;
    }

    void SandboxLayer::BuildCube()
    {
        for (const Entity entity : m_CubeEntities)
        {
            m_Scene.DestroyEntity(entity);
        }
        m_CubeEntities.clear();

        const std::size_t side = CubeSides.at(static_cast<std::size_t>(m_CubeSize));
        const float start = -0.5f * m_Spacing * static_cast<float>(side - 1);
        m_CubeEntities.reserve((side * side * side) + (MaxLightsPerSide * MaxLightsPerSide * MaxLightsPerSide));
        for (std::size_t y = 0; y < side; ++y)
        {
            for (std::size_t z = 0; z < side; ++z)
            {
                for (std::size_t x = 0; x < side; ++x)
                {
                    const bool cube = (x + y + z) % 2 == 0;
                    const AssetHandle<Material> material = m_ObjectMaterials.at(((z % 2) * 2) + (x % 2));
                    const glm::vec3 position(start + (m_Spacing * static_cast<float>(x)), m_Spacing * static_cast<float>(y + 1),
                                             start + (m_Spacing * static_cast<float>(z)));
                    Entity object = AddObject("Object", cube ? AssetManager::CubeMesh : AssetManager::SphereMesh, material, {.Position = position});
                    if (m_Spin)
                    {
                        object.Add<SpinComponent>(SpinComponent{.Speed = 0.5f + (0.25f * static_cast<float>((x + y + z) % 5))});
                    }
                }
            }
        }
        PlaceLights(side, start);
        ResizeGround((m_Spacing * static_cast<float>(side)) + (2.0f * GroundMargin));
    }

    void SandboxLayer::PlaceLights(std::size_t side, float start)
    {
        m_LightCount = 0;
        if (side < 2)
        {
            return;
        }
        const std::size_t gaps = side - 1;
        const std::size_t count = std::clamp((gaps + GapsPerLight - 1) / GapsPerLight, std::size_t{1}, MaxLightsPerSide);
        const auto gapPosition = [this, gaps, count, start](std::size_t light)
        {
            const std::size_t gap = (((2 * light) + 1) * gaps) / (2 * count);
            return start + (m_Spacing * (static_cast<float>(gap) + 0.5f));
        };
        for (std::size_t y = 0; y < count; ++y)
        {
            for (std::size_t z = 0; z < count; ++z)
            {
                for (std::size_t x = 0; x < count; ++x)
                {
                    const std::size_t colorIndex = m_LightCount % LightColors.size();
                    const glm::vec3 position(gapPosition(x), gapPosition(y) - start + m_Spacing, gapPosition(z));
                    Entity bulb = AddObject("Point light", AssetManager::SphereMesh, m_BulbMaterials.at(colorIndex),
                                            {.Position = position, .Scale = glm::vec3(BulbSize)});
                    bulb.Get<MeshRendererComponent>().CastShadows = false;
                    bulb.Add<PointLightComponent>(
                        PointLightComponent{.Color = LightColors.at(colorIndex), .Intensity = LightIntensity, .Range = 3.0f * m_Spacing});
                    ++m_LightCount;
                }
            }
        }
    }

    void SandboxLayer::PlaceModel()
    {
        const std::filesystem::path folder = m_Assets->GetDirectory() / "models";
        std::error_code error;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error))
        {
            const std::string extension = entry.path().extension().string();
            if (std::ranges::find(ModelExtensions, extension) == ModelExtensions.end())
            {
                continue;
            }
            const Model* model = m_Assets->Get(m_Assets->ImportModel(entry.path()));
            if (model != nullptr)
            {
                m_Model = CreateModelEntities(m_Scene, *model, entry.path().stem().string());
                m_Model.Get<TransformComponent>().Position = ModelPosition;
                return;
            }
        }
        QUASAR_WARN("The sandbox shows no model until a glTF, GLB, FBX or OBJ file is in '{}'", folder.generic_string());
    }

    void SandboxLayer::ResizeGround(float size)
    {
        m_Ground.Get<TransformComponent>().Scale = {size, size, 1.0f};
        if (const MaterialDescription* ground = m_Assets->GetDescription(m_GroundMaterial); ground != nullptr)
        {
            MaterialDescription tiled = *ground;
            tiled.Values.insert_or_assign("Tiling", glm::vec2(size / GroundTileSize));
            m_Assets->SetDescription(m_GroundMaterial, std::move(tiled));
        }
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
