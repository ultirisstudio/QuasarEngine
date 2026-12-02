#pragma once

#include <quasar/asset/AssetHandle.h>
#include <quasar/core/Base.h>
#include <quasar/scene/Scene.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Quasar
{
    class AssetManager;
    class Environment;
    class Framebuffer;
    class SceneRenderer;
    struct SceneRendererSettings;
}

namespace Quasar::Sandbox
{
    class ReferenceViews
    {
    public:
        enum class Content : std::uint8_t
        {
            TestScene,
            ClosedRoom,
            Sponza
        };

        struct View
        {
            std::string_view Name;
            Content Shown = Content::TestScene;
            glm::vec3 Position{0.0f};
            glm::vec3 Target{0.0f};
            std::optional<glm::vec2> Sun{};
            glm::vec3 SunColor{1.0f};
            float SunIntensity = 1.0f;
            float SkyIntensity = 0.25f;
            bool Fog = false;
        };

        void Start(AssetManager& assets, AssetHandle<Environment> sky, const SceneRendererSettings& settings, std::filesystem::path folder, bool closeWhenDone);
        void Update();
        void DrawOptions(AssetManager& assets, AssetHandle<Environment> sky, const SceneRendererSettings& settings);
        bool IsRunning() const { return m_Next < m_Views.size(); }

    private:
        bool BuildScene(const View& view);
        void Capture(const View& view);
        void Finish();
        std::optional<std::filesystem::path> FindSponza() const;

        AssetManager* m_Assets = nullptr;
        AssetHandle<Environment> m_Sky;
        Scope<SceneRenderer> m_Renderer;
        Scope<Framebuffer> m_Target;
        Scope<Scene> m_Scene;
        std::vector<View> m_Views;
        std::optional<std::filesystem::path> m_Sponza;
        std::filesystem::path m_Folder;
        std::string m_FolderText = "references";
        std::string m_Status;
        std::size_t m_Next = 0;
        std::size_t m_Saved = 0;
        int m_Frame = 0;
        bool m_CloseWhenDone = false;
    };
}
