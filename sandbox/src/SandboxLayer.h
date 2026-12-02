#pragma once

#include "EntitiesPanel.h"
#include "ReferenceViews.h"
#include "TestScene.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/core/Layer.h>
#include <quasar/imgui/PerformanceMonitor.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/FlyCameraController.h>
#include <quasar/scene/Scene.h>
#include <quasar/time/Timestep.h>

#include <string>
#include <vector>

namespace Quasar
{
    class AssetManager;
    class Environment;
    class Event;
}

namespace Quasar::Sandbox
{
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
        void LoadModel();
        void FindModels();
        void DrawScenePanel();
        void DrawSkyOptions();
        void DrawSunOptions();
        void DrawFogOptions();
        void DrawProbeOptions();
        void DrawModelOptions();
        void FollowSkySun();
        void UpdateSun();
        void SetLooking(bool looking);

        Scene m_Scene;
        TestScene m_TestScene;
        Entity m_Camera;
        Entity m_Sun;
        Entity m_Sky;
        Entity m_Fog;
        Entity m_Probes;
        FlyCameraController m_CameraController;
        PerformanceMonitor m_Performance;
        EntitiesPanel m_EntitiesPanel;
        ReferenceViews m_ReferenceViews;
        AssetManager* m_Assets = nullptr;
        AssetHandle<Environment> m_SkyMap;
        std::string m_ModelFile = "models/";
        std::vector<std::string> m_FoundModels;
        std::string m_ModelStatus;
        float m_SkyRotation = 0.0f;
        float m_SunAzimuth = 30.0f;
        float m_SunElevation = 50.0f;
        bool m_SunFollowsSky = true;
        bool m_Ready = false;
        bool m_Looking = false;
    };
}
