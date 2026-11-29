#pragma once

#include "EntitiesPanel.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetManager.h>
#include <quasar/core/Base.h>
#include <quasar/core/Layer.h>
#include <quasar/imgui/PerformanceMonitor.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/FlyCameraController.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/components/TransformComponent.h>
#include <quasar/time/Timestep.h>

#include <glm/vec4.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Quasar
{
    class Event;
    class GraphicsContext;
}

namespace Quasar::Sandbox
{
    struct SandboxMaterial
    {
        std::string_view Name;
        std::string_view TestTexture;
    };

    class SandboxLayer final : public Layer
    {
    public:
        SandboxLayer();

        void OnAttach() override;
        void OnDetach() override;
        void OnUpdate(Timestep timestep) override;
        void OnRender() override;
        void OnImGuiRender() override;
        void OnEvent(Event& event) override;

    private:
        bool CreateScene();
        bool CreateMaterials();
        AssetHandle<Material> ImportPbrMaterial(const SandboxMaterial& description);
        Entity AddObject(std::string name, AssetHandle<Mesh> mesh, AssetHandle<Material> material, const TransformComponent& transform);
        void PlaceModel();
        void BuildCube();
        void PlaceLights(std::size_t side, float start);
        void ResizeGround(float size);
        void DrawScenePanel();
        void DrawCubeOptions();
        void DrawSkyOptions();
        void DrawSunOptions();
        void UpdateSun();
        void SetLooking(bool looking);

        Scene m_Scene;
        Entity m_Camera;
        Entity m_Sun;
        Entity m_Sky;
        Entity m_Ground;
        FlyCameraController m_CameraController;
        PerformanceMonitor m_Performance;
        EntitiesPanel m_EntitiesPanel;
        AssetManager* m_Assets = nullptr;
        AssetHandle<Environment> m_SkyMap;
        Entity m_Model;
        AssetHandle<Material> m_GroundMaterial;
        std::array<AssetHandle<Material>, 4> m_ObjectMaterials{};
        std::vector<AssetHandle<Material>> m_BulbMaterials;
        std::vector<Entity> m_CubeEntities;
        std::size_t m_LightCount = 0;
        int m_CubeSize = 1;
        float m_Spacing = 2.0f;
        bool m_Spin = false;
        float m_SkyRotation = 0.0f;
        float m_SunAzimuth = 30.0f;
        float m_SunElevation = 50.0f;
        bool m_Ready = false;
        bool m_Looking = false;
    };
}
