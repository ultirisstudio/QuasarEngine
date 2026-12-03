#include "ReferenceViews.h"

#include "TestScene.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/asset/Model.h>
#include <quasar/core/Application.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/effects/Bloom.h>
#include <quasar/renderer/effects/PostProcessing.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/Panorama.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/ModelEntities.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/scene/components/CameraComponent.h>
#include <quasar/scene/components/DirectionalLightComponent.h>
#include <quasar/scene/components/FogComponent.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/PointLightComponent.h>
#include <quasar/scene/components/SkyboxComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <system_error>
#include <utility>

namespace Quasar::Sandbox
{
    namespace
    {
        constexpr std::uint32_t CaptureWidth = 1280;
        constexpr std::uint32_t CaptureHeight = 720;
        constexpr int SettleFrames = 60;
        constexpr float BakeBudget = 50.0f;
        constexpr float FogDensity = 0.05f;
        constexpr float FogFalloff = 0.15f;
        constexpr glm::vec3 RoomSize{8.0f, 4.0f, 8.0f};
        constexpr glm::vec3 LampColor{1.0f, 0.75f, 0.45f};
        constexpr float LampIntensity = 2.0f;
        constexpr float LampRange = 8.0f;
        constexpr float LampBrightness = 4.0f;

        constexpr std::array<ReferenceViews::View, 7> AllViews{
            ReferenceViews::View{.Name = "day", .Position = {-24.0f, 16.0f, 24.0f}, .Target = {0.0f, 2.0f, 0.0f}},
            ReferenceViews::View{.Name = "sunset",
                                 .Position = {-18.0f, 3.0f, 18.0f},
                                 .Target = {0.0f, 2.0f, 0.0f},
                                 .Sun = glm::vec2(60.0f, 4.0f),
                                 .SunColor = {1.0f, 0.55f, 0.3f},
                                 .SunIntensity = 1.5f,
                                 .Fog = true},
            ReferenceViews::View{.Name = "night", .Position = {-14.0f, 6.0f, 14.0f}, .Target = {0.0f, 2.0f, 0.0f}, .SunIntensity = 0.0f, .SkyIntensity = 0.01f},
            ReferenceViews::View{
                .Name = "closed-room", .Shown = ReferenceViews::Content::ClosedRoom, .Position = {-3.0f, 1.7f, 3.0f}, .Target = {1.0f, 1.0f, -1.0f}},
            ReferenceViews::View{.Name = "sponza-outside",
                                 .Shown = ReferenceViews::Content::Sponza,
                                 .Position = {-31.0f, 18.0f, 41.6f},
                                 .Target = {-24.5f, 16.4f, 32.9f},
                                 .Fog = true},
            ReferenceViews::View{.Name = "sponza-courtyard",
                                 .Shown = ReferenceViews::Content::Sponza,
                                 .Position = {10.5f, 7.5f, -1.9f},
                                 .Target = {0.5f, 7.2f, -1.1f},
                                 .Fog = true},
            ReferenceViews::View{.Name = "sponza-gallery",
                                 .Shown = ReferenceViews::Content::Sponza,
                                 .Position = {11.5f, 7.1f, -4.9f},
                                 .Target = {1.7f, 6.9f, -3.0f},
                                 .Fog = true},
        };

        bool NameContains(const std::filesystem::path& file, std::string_view word)
        {
            std::string name = PathToUtf8(file.filename());
            std::ranges::transform(name, name.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
            return name.find(word) != std::string::npos;
        }

        void AddQuad(Scene& scene, std::string name, AssetHandle<Material> material, const glm::vec3& position, const glm::quat& rotation,
                     const glm::vec3& scale)
        {
            Entity entity = scene.CreateEntity(std::move(name));
            entity.Get<TransformComponent>() = {.Position = position, .Rotation = rotation, .Scale = scale};
            entity.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::QuadMesh, .Material = material});
        }
    }

    void ReferenceViews::Start(AssetManager& assets, AssetHandle<Environment> sky, const SceneRendererSettings& settings, std::filesystem::path folder,
                               bool closeWhenDone)
    {
        Application& application = Application::Get();
        m_Assets = &assets;
        m_Sky = sky;
        m_Folder = std::move(folder);
        m_CloseWhenDone = closeWhenDone;
        GraphicsContext* context = application.GetWindow().GetGraphicsContext();
        if (m_Renderer == nullptr && application.GetRenderer() != nullptr && context != nullptr)
        {
            m_Renderer = SceneRenderer::Create(*application.GetRenderer(), assets, settings);
            m_Target = context->CreateFramebuffer({.Width = CaptureWidth, .Height = CaptureHeight});
            if (m_Renderer != nullptr)
            {
                m_Renderer->GetPostProcessing().Add(Bloom::Create(*context));
            }
        }
        std::error_code error;
        std::filesystem::create_directories(m_Folder, error);
        if (m_Renderer == nullptr || m_Target == nullptr || error)
        {
            m_Status = fmt::format("Cannot capture the reference views into '{}'", PathToUtf8(m_Folder));
            QUASAR_ERROR("{}", m_Status);
            Finish();
            return;
        }
        SceneRendererSettings captured = settings;
        captured.LightProbes.FrameBudget = BakeBudget;
        m_Renderer->SetSettings(captured);

        m_Sponza = FindSponza();
        m_Views.clear();
        for (const View& view : AllViews)
        {
            if (view.Shown != Content::Sponza || m_Sponza)
            {
                m_Views.push_back(view);
            }
        }
        if (!m_Sponza)
        {
            QUASAR_WARN("No Sponza model in the models folder of the sandbox: its reference views are skipped");
        }
        m_Next = 0;
        m_Saved = 0;
        m_Frame = 0;
    }

    void ReferenceViews::Update()
    {
        if (!IsRunning())
        {
            return;
        }
        const View& view = m_Views[m_Next];
        if (m_Frame == 0)
        {
            if (!BuildScene(view))
            {
                QUASAR_ERROR("Cannot build the reference view '{}'", view.Name);
                m_Scene.reset();
                ++m_Next;
                return;
            }
            m_Renderer->BakeLightProbes();
            m_Frame = 1;
        }
        m_Renderer->Render(*m_Scene, m_Target.get());
        if (m_Renderer->IsBakingLightProbes())
        {
            m_Status = fmt::format("Baking the light probes of {} of {}: {}", m_Next + 1, m_Views.size(), view.Name);
            return;
        }
        m_Status = fmt::format("Capturing {} of {}: {}", m_Next + 1, m_Views.size(), view.Name);
        if (m_Frame++ < SettleFrames)
        {
            return;
        }
        Capture(view);
        m_Scene.reset();
        m_Frame = 0;
        if (++m_Next == m_Views.size())
        {
            Finish();
        }
    }

    void ReferenceViews::DrawOptions(AssetManager& assets, AssetHandle<Environment> sky, const SceneRendererSettings& settings)
    {
        ImGui::SeparatorText("Reference views");
        ImGui::BeginDisabled(IsRunning());
        ImGui::InputText("Folder", &m_FolderText);
        ImGui::SameLine();
        if (ImGui::Button("Capture"))
        {
            Start(assets, sky, settings, PathFromUtf8(m_FolderText), false);
        }
        ImGui::EndDisabled();
        if (!m_Status.empty())
        {
            ImGui::TextUnformatted(m_Status.c_str());
        }
    }

    bool ReferenceViews::BuildScene(const View& view)
    {
        m_Scene = CreateScope<Scene>();
        Scene& scene = *m_Scene;
        scene.SetViewportSize(CaptureWidth, CaptureHeight);

        Entity camera = scene.CreateEntity("Camera");
        camera.Get<TransformComponent>().Position = view.Position;
        camera.Get<TransformComponent>().Rotation = glm::quatLookAt(glm::normalize(view.Target - view.Position), glm::vec3(0.0f, 1.0f, 0.0f));
        camera.Add<CameraComponent>().Camera.SetPerspective({.VerticalFov = glm::radians(60.0f), .Near = 0.1f, .Far = 500.0f});

        glm::vec2 sun = view.Sun.value_or(glm::vec2(30.0f, 50.0f));
        glm::vec3 sunColor = view.SunColor;
        const Environment* environment = m_Assets->Get(m_Sky);
        const std::optional<PanoramaSun> skySun = environment != nullptr ? environment->GetSun() : std::nullopt;
        if (!view.Sun && skySun)
        {
            const glm::vec3 toward = skySun->Direction;
            sun = {glm::degrees(std::atan2(toward.x, toward.z)), glm::degrees(std::asin(std::clamp(toward.y, -1.0f, 1.0f)))};
            sunColor = skySun->Color;
        }
        Entity light = scene.CreateEntity("Sun");
        light.Get<TransformComponent>().Rotation =
            glm::angleAxis(glm::radians(sun.x), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(glm::radians(-sun.y), glm::vec3(1.0f, 0.0f, 0.0f));
        light.Add<DirectionalLightComponent>(DirectionalLightComponent{.Color = sunColor, .Intensity = view.SunIntensity, .Ambient = 0.25f});
        scene.CreateEntity("Sky").Add<SkyboxComponent>(SkyboxComponent{.Map = m_Sky, .Intensity = view.SkyIntensity});
        if (view.Fog)
        {
            scene.CreateEntity("Fog").Add<FogComponent>(FogComponent{.Density = FogDensity, .Falloff = FogFalloff});
        }

        switch (view.Shown)
        {
            case Content::TestScene:
            {
                TestScene test;
                return test.Create(scene, *m_Assets);
            }
            case Content::ClosedRoom:
            {
                const AssetHandle<Material> bricks = m_Assets->ImportPbrMaterial("materials/Bricks");
                const AssetHandle<Material> tiles = m_Assets->ImportPbrMaterial("materials/Tiles");
                const AssetHandle<Material> wood = m_Assets->ImportPbrMaterial("materials/Wood");
                const AssetHandle<Material> metal = m_Assets->ImportPbrMaterial("materials/Metal");
                const AssetHandle<Material> lamp = m_Assets->CreateMaterial(
                    {.Pipeline = std::string(PipelineLibrary::Unlit), .Values = {{"Color", glm::vec4(LampColor * LampBrightness, 1.0f)}}});
                const glm::vec3 half = RoomSize * 0.5f;
                const glm::vec3 up(0.0f, 1.0f, 0.0f);
                const glm::vec3 side(1.0f, 0.0f, 0.0f);
                AddQuad(scene, "Floor", tiles, {0.0f, 0.0f, 0.0f}, glm::angleAxis(glm::radians(-90.0f), side), {RoomSize.x, RoomSize.z, 1.0f});
                AddQuad(scene, "Ceiling", wood, {0.0f, RoomSize.y, 0.0f}, glm::angleAxis(glm::radians(90.0f), side), {RoomSize.x, RoomSize.z, 1.0f});
                AddQuad(scene, "Back wall", bricks, {0.0f, half.y, -half.z}, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), {RoomSize.x, RoomSize.y, 1.0f});
                AddQuad(scene, "Front wall", bricks, {0.0f, half.y, half.z}, glm::angleAxis(glm::radians(180.0f), up), {RoomSize.x, RoomSize.y, 1.0f});
                AddQuad(scene, "Left wall", bricks, {-half.x, half.y, 0.0f}, glm::angleAxis(glm::radians(90.0f), up), {RoomSize.z, RoomSize.y, 1.0f});
                AddQuad(scene, "Right wall", bricks, {half.x, half.y, 0.0f}, glm::angleAxis(glm::radians(-90.0f), up), {RoomSize.z, RoomSize.y, 1.0f});
                for (const float x : {-2.0f, 2.0f})
                {
                    Entity bulb = scene.CreateEntity("Lamp");
                    bulb.Get<TransformComponent>() = {.Position = {x, RoomSize.y - 0.6f, 0.0f}, .Scale = glm::vec3(0.2f)};
                    bulb.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::SphereMesh, .Material = lamp});
                    bulb.Add<PointLightComponent>(PointLightComponent{.Color = LampColor, .Intensity = LampIntensity, .Range = LampRange});
                }
                Entity crate = scene.CreateEntity("Crate");
                crate.Get<TransformComponent>() = {.Position = {1.5f, 0.5f, -1.5f}, .Scale = glm::vec3(1.0f)};
                crate.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::CubeMesh, .Material = wood});
                Entity block = scene.CreateEntity("Block");
                block.Get<TransformComponent>() = {.Position = {-1.0f, 0.75f, -2.5f}, .Scale = {1.0f, 1.5f, 1.0f}};
                block.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::CubeMesh, .Material = metal});
                return bricks.IsValid() && tiles.IsValid() && wood.IsValid() && metal.IsValid() && lamp.IsValid();
            }
            case Content::Sponza:
            {
                const Model* model = m_Sponza ? m_Assets->Get(m_Assets->ImportModel(*m_Sponza)) : nullptr;
                if (model == nullptr)
                {
                    return false;
                }
                CreateModelEntities(scene, *model, "Sponza");
                return true;
            }
        }
        return false;
    }

    void ReferenceViews::Capture(const View& view)
    {
        const std::optional<Image> image = m_Target->ReadImage(0);
        const std::filesystem::path file = m_Folder / PathFromUtf8(fmt::format("{:02}-{}.png", m_Next + 1, view.Name));
        if (image && image->WritePng(file))
        {
            ++m_Saved;
            QUASAR_INFO("Saved the reference view '{}'", PathToUtf8(file));
        }
        else
        {
            QUASAR_ERROR("Cannot save the reference view '{}'", PathToUtf8(file));
        }
    }

    void ReferenceViews::Finish()
    {
        m_Next = m_Views.size();
        if (m_Saved > 0)
        {
            m_Status = fmt::format("Saved {} reference views into '{}'", m_Saved, PathToUtf8(m_Folder));
        }
        if (m_CloseWhenDone)
        {
            Application::Get().Close();
        }
    }

    std::optional<std::filesystem::path> ReferenceViews::FindSponza() const
    {
        const std::filesystem::path folder = m_Assets->GetDirectory() / "models";
        std::error_code error;
        std::vector<std::filesystem::path> found;
        for (auto entry = std::filesystem::recursive_directory_iterator(folder, error); !error && entry != std::filesystem::recursive_directory_iterator();
             entry.increment(error))
        {
            if (entry->is_regular_file(error) && AssetManager::CanImportModel(entry->path()) && NameContains(entry->path(), "sponza"))
            {
                found.push_back(entry->path().lexically_relative(m_Assets->GetDirectory()));
            }
        }
        if (found.empty())
        {
            return std::nullopt;
        }
        const auto isMain = [](const std::filesystem::path& file) { return NameContains(file, "main"); };
        std::ranges::sort(found, [&isMain](const std::filesystem::path& first, const std::filesystem::path& second)
                          { return isMain(first) != isMain(second) ? isMain(first) : first < second; });
        return found.front();
    }
}
