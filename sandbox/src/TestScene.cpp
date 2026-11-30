#include "TestScene.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/PointLightComponent.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <utility>

namespace Quasar::Sandbox
{
    namespace
    {
        constexpr std::array<std::size_t, 6> CubeSides{5, 10, 15, 20, 25, 30};
        constexpr float GroundMargin = 10.0f;
        constexpr float GroundTileSize = 2.0f;
        constexpr float BulbSize = 0.25f;
        constexpr float BulbBrightness = 3.0f;
        constexpr float LightBrightness = 0.06f;
        constexpr float LightReach = 0.75f;
        constexpr int MaxLightsPerSide = 16;
        constexpr std::array<glm::vec3, 6> LightColors{glm::vec3(1.0f, 0.6f, 0.3f), glm::vec3(0.3f, 0.5f, 1.0f), glm::vec3(0.4f, 1.0f, 0.4f),
                                                       glm::vec3(1.0f, 0.3f, 0.8f), glm::vec3(1.0f, 0.9f, 0.3f), glm::vec3(0.3f, 1.0f, 1.0f)};
        constexpr std::string_view GroundMaterial = "Ground";
        constexpr std::array<std::string_view, 4> ObjectMaterials{"Bricks", "Metal", "Wood", "Tiles"};

        struct SpinComponent
        {
            float Speed = 0.0f;
        };
    }

    bool TestScene::Create(Scene& scene, AssetManager& assets)
    {
        m_Scene = &scene;
        m_Assets = &assets;
        if (!CreateMaterials())
        {
            return false;
        }
        ShowGround(true);
        ShowCube(true);
        return true;
    }

    void TestScene::Update(Timestep timestep)
    {
        m_Scene->ForEach<TransformComponent, SpinComponent>(
            [timestep](Entity /*entity*/, TransformComponent& transform, const SpinComponent& spin)
            { transform.Rotation = glm::angleAxis(spin.Speed * timestep.GetSeconds(), glm::vec3(0.0f, 1.0f, 0.0f)) * transform.Rotation; });
    }

    void TestScene::DrawOptions()
    {
        ImGui::SeparatorText("Test scene");
        if (bool shown = m_Ground.IsValid(); ImGui::Checkbox("Ground", &shown))
        {
            ShowGround(shown);
        }
        ImGui::SameLine();
        if (bool shown = m_CubeShown; ImGui::Checkbox("Cube of objects", &shown))
        {
            ShowCube(shown);
        }
        DrawGroundOptions();
        DrawCubeOptions();
    }

    bool TestScene::CreateMaterials()
    {
        const auto import = [this](std::string_view name) { return m_Assets->ImportPbrMaterial(std::filesystem::path("materials") / name); };
        m_GroundMaterial = import(GroundMaterial);
        std::ranges::transform(ObjectMaterials, m_ObjectMaterials.begin(), import);
        for (const glm::vec3& color : LightColors)
        {
            m_BulbMaterials.push_back(
                m_Assets->CreateMaterial({.Pipeline = std::string(PipelineLibrary::Unlit), .Values = {{"Color", glm::vec4(color * BulbBrightness, 1.0f)}}}));
        }
        const auto created = [](AssetHandle<Material> material) { return material.IsValid(); };
        return m_GroundMaterial.IsValid() && std::ranges::all_of(m_ObjectMaterials, created) && std::ranges::all_of(m_BulbMaterials, created);
    }

    void TestScene::ShowGround(bool shown)
    {
        if (!shown)
        {
            if (m_Ground.IsValid())
            {
                m_Scene->DestroyEntity(m_Ground);
            }
            m_Ground = {};
            return;
        }
        if (m_Ground.IsValid())
        {
            return;
        }
        m_Ground = m_Scene->CreateEntity("Ground");
        m_Ground.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        m_Ground.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = AssetManager::QuadMesh, .Material = m_GroundMaterial});
        ResizeGround();
    }

    void TestScene::ShowCube(bool shown)
    {
        m_CubeShown = shown;
        if (shown)
        {
            BuildCube();
        }
        else
        {
            DestroyCube();
        }
    }

    void TestScene::BuildCube()
    {
        DestroyCube();
        m_LightsPerSide = std::min(m_LightsPerSide, GetMostLightsPerSide());
        const std::size_t side = CubeSides.at(m_CubeSize);
        const float start = -0.5f * m_Spacing * static_cast<float>(side - 1);
        const auto lights = static_cast<std::size_t>(m_LightsPerSide);
        m_CubeEntities.reserve((side * side * side) + (lights * lights * lights));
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
        m_GroundSize = (m_Spacing * static_cast<float>(side)) + (2.0f * GroundMargin);
        ResizeGround();
    }

    void TestScene::DestroyCube()
    {
        for (const Entity entity : m_CubeEntities)
        {
            if (entity.IsValid())
            {
                m_Scene->DestroyEntity(entity);
            }
        }
        m_CubeEntities.clear();
        m_LightCount = 0;
    }

    void TestScene::PlaceLights(std::size_t side, float start)
    {
        const std::size_t gaps = side - 1;
        const auto count = static_cast<std::size_t>(m_LightsPerSide);
        if (count == 0)
        {
            return;
        }
        const float lightGap = m_Spacing * static_cast<float>(side) / static_cast<float>(count);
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
                    bulb.Add<PointLightComponent>(PointLightComponent{
                        .Color = LightColors.at(colorIndex), .Intensity = LightBrightness * lightGap * lightGap, .Range = LightReach * lightGap});
                    ++m_LightCount;
                }
            }
        }
    }

    void TestScene::ResizeGround()
    {
        if (!m_Ground.IsValid())
        {
            return;
        }
        m_Ground.Get<TransformComponent>().Scale = {m_GroundSize, m_GroundSize, 1.0f};
        if (const MaterialDescription* ground = m_Assets->GetDescription(m_GroundMaterial); ground != nullptr)
        {
            MaterialDescription tiled = *ground;
            tiled.Values.insert_or_assign("Tiling", glm::vec2(m_GroundSize / GroundTileSize));
            m_Assets->SetDescription(m_GroundMaterial, std::move(tiled));
        }
    }

    int TestScene::GetMostLightsPerSide() const
    {
        return std::min(static_cast<int>(CubeSides.at(m_CubeSize)) - 1, MaxLightsPerSide);
    }

    Entity TestScene::AddObject(std::string name, AssetHandle<Mesh> mesh, AssetHandle<Material> material, const TransformComponent& transform)
    {
        Entity entity = m_Scene->CreateEntity(std::move(name));
        entity.Get<TransformComponent>() = transform;
        entity.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = mesh, .Material = material});
        m_CubeEntities.push_back(entity);
        return entity;
    }

    void TestScene::DrawGroundOptions()
    {
        if (!m_Ground.IsValid())
        {
            return;
        }
        if (ImGui::SliderFloat("Ground size", &m_GroundSize, 10.0f, 200.0f, "%.0f m"))
        {
            ResizeGround();
        }
    }

    void TestScene::DrawCubeOptions()
    {
        if (!m_CubeShown)
        {
            return;
        }
        const std::string label = fmt::format("{0}x{0}x{0}", CubeSides.at(m_CubeSize));
        bool rebuild = false;
        if (ImGui::BeginCombo("Cube size", label.c_str()))
        {
            for (std::size_t index = 0; index < CubeSides.size(); ++index)
            {
                const std::size_t side = CubeSides.at(index);
                if (ImGui::Selectable(fmt::format("{0}x{0}x{0} ({1} objects)", side, side * side * side).c_str(), m_CubeSize == index))
                {
                    m_CubeSize = index;
                    rebuild = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("Spacing", &m_Spacing, 1.5f, 4.0f, "%.1f");
        rebuild = ImGui::IsItemDeactivatedAfterEdit() || rebuild;
        ImGui::SliderInt("Lights per side", &m_LightsPerSide, 0, GetMostLightsPerSide());
        rebuild = ImGui::IsItemDeactivatedAfterEdit() || rebuild;
        rebuild = ImGui::Checkbox("Spin the objects", &m_Spin) || rebuild;
        if (rebuild)
        {
            BuildCube();
        }
        ImGui::TextUnformatted(fmt::format("{} objects, {} point lights", m_CubeEntities.size() - m_LightCount, m_LightCount).c_str());
    }
}
