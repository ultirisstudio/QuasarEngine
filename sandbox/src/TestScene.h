#pragma once

#include <quasar/asset/AssetHandle.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/components/TransformComponent.h>
#include <quasar/time/Timestep.h>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace Quasar
{
    class AssetManager;
    class Material;
    class Mesh;
    class Scene;
}

namespace Quasar::Sandbox
{
    class TestScene
    {
    public:
        bool Create(Scene& scene, AssetManager& assets);
        void Update(Timestep timestep);
        void DrawOptions();

    private:
        bool CreateMaterials();
        void ShowGround(bool shown);
        void ShowCube(bool shown);
        void BuildCube();
        void DestroyCube();
        void PlaceLights(std::size_t side, float start);
        void ResizeGround();
        int GetMostLightsPerSide() const;
        Entity AddObject(std::string name, AssetHandle<Mesh> mesh, AssetHandle<Material> material, const TransformComponent& transform);
        void DrawGroundOptions();
        void DrawCubeOptions();

        Scene* m_Scene = nullptr;
        AssetManager* m_Assets = nullptr;
        Entity m_Ground;
        AssetHandle<Material> m_GroundMaterial;
        std::array<AssetHandle<Material>, 4> m_ObjectMaterials{};
        std::vector<AssetHandle<Material>> m_BulbMaterials;
        std::vector<Entity> m_CubeEntities;
        std::size_t m_LightCount = 0;
        std::size_t m_CubeSize = 1;
        int m_LightsPerSide = 2;
        float m_Spacing = 2.0f;
        float m_GroundSize = 0.0f;
        bool m_CubeShown = false;
        bool m_Spin = false;
    };
}
