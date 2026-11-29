#pragma once

/// \file
/// \brief The application: it creates the window and the renderer, owns the layers and runs the main loop.
/// \author Kurogenshi
/// \date 2026-10-24

#include <quasar/core/Base.h>
#include <quasar/core/Layer.h>
#include <quasar/core/LayerStack.h>
#include <quasar/core/Window.h>
#include <quasar/events/Event.h>
#include <quasar/imgui/ImGuiLayer.h>
#include <quasar/input/Gamepads.h>
#include <quasar/time/Timer.h>

#include <glm/vec4.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Quasar
{
    class FrameProfiler;
    class AssetManager;
    class PipelineLibrary;
    class Renderer;
    class SceneRenderer;

    /// @brief Settings used to create the application.
    struct ApplicationSpecification
    {
        /// Name of the studio that makes the application. It is the parent folder of the user data folder, so use the
        /// same one for all the applications of a studio. See GetUserDataDirectory().
        std::string Organization = "Ultiris Studio";

        /// Name of the application, used in the logs and as the name of its user data folder. Never change it once the
        /// application is released, or its users lose their files. See GetUserDataDirectory().
        std::string Name = "Quasar Engine";

        /// Directory used as the current directory, so that relative paths start from it. A relative directory starts
        /// from the directory the program was started from. Empty keeps the current directory.
        std::filesystem::path WorkingDirectory{};

        std::vector<std::string> Arguments{}; ///< Command-line arguments, without the name of the program.
        WindowSpecification Window{};         ///< Settings of the main window, created with the application.
        ImGuiSpecification ImGui{};           ///< Settings of the ImGui windows.

        /// Color the window is cleared with at the start of each frame, before the layers are rendered, with a depth of
        /// 1. No value leaves the window as the previous frame left it.
        std::optional<glm::vec4> ClearColor = glm::vec4(0.1f, 0.1f, 0.1f, 1.0f);
    };

    /// @brief The application: it creates the window and the renderer, owns the layers and runs the main loop.
    ///
    /// An application is built by adding layers to it, then calling Run(). Only one application can exist at a time,
    /// and it can be reached from anywhere with Get().
    ///
    /// When the window has a graphics context, the application also creates a Renderer, a SceneRenderer that draws with
    /// it, and a PipelineLibrary with the default pipelines, which the layers can use or replace with their own. They
    /// are destroyed after the layers.
    class Application
    {
    public:
        ~Application();

        Application(const Application&) = delete;
        Application& operator=(const Application&) = delete;
        Application(Application&&) = delete;
        Application& operator=(Application&&) = delete;

        /// @brief Creates the application and its window.
        /// @param specification Settings of the application and of its window.
        /// @return The new application, or `nullptr` if an application already exists, if the working directory
        /// cannot be used, or if the window or the renderer cannot be created. The reason is logged as an engine error.
        /// A default pipeline that cannot be added is logged as an engine error, without stopping the application.
        [[nodiscard]] static Scope<Application> Create(const ApplicationSpecification& specification);

        /// @brief Returns the application. An application must exist.
        static Application& Get();

        /// @brief Runs the main loop until the window is closed or Close() is called.
        ///
        /// Each frame, the loop computes the time elapsed since the previous frame, updates every layer, clears the
        /// window with ApplicationSpecification::ClearColor, renders every layer, lets every layer draw its ImGui
        /// windows with Layer::OnImGuiRender() when ImGui is enabled, then shows the image and processes the messages
        /// of the operating system and reads the gamepads. Layers are updated and rendered from the bottom of the stack
        /// to the top. While the window is minimized, or while its drawing area is empty, the layers are still updated
        /// but not rendered.
        ///
        /// Each rendered frame is a frame of the FrameProfiler of the graphics context, with the sections "Update",
        /// "ImGui" for drawing the ImGui windows, and "Swap and events" for showing the image and processing the
        /// messages. See GraphicsContext::GetProfiler(). Each rendered frame also ends with
        /// GraphicsContext::EndFrame(), so that GraphicsContext::GetFrameStatistics() gives the counts of the last one.
        ///
        /// The events of the window and of the gamepads go to the application first, then to the ImGui layer, then to
        /// the layers from the top of the stack to the bottom, until one of them handles them. Closing the window stops
        /// the loop.
        ///
        /// Layers added or removed during a frame, by a layer or by an event, are added or removed at the end of the
        /// frame, in the order they were asked for. The layers being updated, rendered or receiving an event never
        /// change while they are being gone through.
        void Run();

        /// @brief Asks the main loop to stop at the end of the current frame.
        void Close();

        /// @brief Adds a regular layer above the other regular layers. See LayerStack::PushLayer().
        ///
        /// During the main loop, the layer is added and attached at the end of the current frame. Otherwise it is
        /// added right away.
        /// @param layer The layer to add. It must not be empty.
        /// @return The layer, which stays at the same address until it is removed.
        Layer& PushLayer(Scope<Layer> layer);

        /// @brief Adds an overlay above every layer. See LayerStack::PushOverlay().
        ///
        /// During the main loop, the overlay is added and attached at the end of the current frame. Otherwise it is
        /// added right away.
        /// @param overlay The overlay to add. It must not be empty.
        /// @return The overlay, which stays at the same address until it is removed.
        Layer& PushOverlay(Scope<Layer> overlay);

        /// @brief Detaches, removes and destroys a regular layer. See LayerStack::PopLayer().
        ///
        /// During the main loop, this happens at the end of the current frame, so a layer can remove itself.
        /// Otherwise it happens right away. Removing the same layer again in the same frame does nothing.
        /// @param layer A regular layer of this application.
        void PopLayer(Layer& layer);

        /// @brief Detaches, removes and destroys an overlay. See LayerStack::PopOverlay().
        ///
        /// During the main loop, this happens at the end of the current frame, so an overlay can remove itself.
        /// Otherwise it happens right away. Removing the same overlay again in the same frame does nothing.
        /// @param overlay An overlay of this application.
        void PopOverlay(Layer& overlay);

        /// @brief Returns the main window.
        Window& GetWindow() { return *m_Window; }

        /// @brief Returns the gamepads, read once per frame by the main loop.
        Gamepads& GetGamepads() { return m_Gamepads; }

        /// @brief Returns the gamepads, read once per frame by the main loop.
        const Gamepads& GetGamepads() const { return m_Gamepads; }

        /// @brief Returns the layer that runs ImGui, or nullptr when ImGui is disabled or the window has no graphics
        /// context. See ImGuiSpecification::Enabled.
        ImGuiLayer* GetImGuiLayer() { return m_ImGuiLayer.get(); }

        /// @brief Returns the renderer of the window, or nullptr when the window has no graphics context.
        Renderer* GetRenderer() { return m_Renderer.get(); }

        /// @brief Returns the scene renderer that draws with GetRenderer(), for the main view of the application, or
        /// nullptr when the window has no graphics context. Other views can create their own SceneRenderer.
        SceneRenderer* GetSceneRenderer() { return m_SceneRenderer.get(); }

        /// @brief Returns the pipelines of the application, which start with the ones of
        /// PipelineLibrary::AddDefaults(), or nullptr when the window has no graphics context.
        PipelineLibrary* GetPipelines() { return m_Pipelines.get(); }

        /// @brief Returns the assets of the application, whose materials use GetPipelines() and which the scene renderer
        /// reads, or nullptr when the window has no graphics context. Its folder is the current directory until
        /// AssetManager::Open() is called.
        AssetManager* GetAssets() { return m_Assets.get(); }

        /// @brief Returns the layers and overlays of the application, from the bottom of the stack to the top.
        ///
        /// Layers added or removed during a frame only appear in it, or leave it, at the end of the frame.
        const LayerStack& GetLayerStack() const { return m_LayerStack; }

        /// @brief Returns the settings the application was created with, including the command-line arguments.
        const ApplicationSpecification& GetSpecification() const { return m_Specification; }

        /// @brief Returns the folder where the application stores the files of the current user, such as its settings
        /// or its saved games. The folder is created if it does not exist yet.
        ///
        /// The folder is named after the organization and the name of the application. See
        /// Quasar::GetUserDataDirectory() for where it is placed.
        /// @return The absolute path of the folder, or no value if a name is not valid or if the folder cannot be found
        /// or created. The reason is logged as an engine error.
        std::optional<std::filesystem::path> GetUserDataDirectory() const;

    private:
        struct Graphics
        {
            Scope<PipelineLibrary> Pipelines;
            Scope<AssetManager> Assets;
            Scope<Quasar::Renderer> Renderer;
            Scope<Quasar::SceneRenderer> SceneRenderer;
        };

        Application(ApplicationSpecification specification, Scope<Window> window, Graphics graphics);

        struct LayerChange
        {
            enum class Type : std::uint8_t
            {
                PushLayer,
                PushOverlay,
                PopLayer,
                PopOverlay
            };

            Type Kind{};
            Scope<Layer> Added{};
            Layer* Removed = nullptr;
        };

        void RenderFrame(FrameProfiler* profiler);
        void OnEvent(Event& event);
        void ApplyLayerChanges();
        bool IsRemovalPending(const Layer& layer) const;

        ApplicationSpecification m_Specification;

        Scope<Window> m_Window;
        Scope<PipelineLibrary> m_Pipelines;
        Scope<AssetManager> m_Assets;
        Scope<Renderer> m_Renderer;
        Scope<SceneRenderer> m_SceneRenderer;
        Gamepads m_Gamepads;
        LayerStack m_LayerStack;
        Scope<ImGuiLayer> m_ImGuiLayer;
        std::vector<LayerChange> m_LayerChanges;
        Timer m_FrameTimer;
        double m_LastFrameTime = 0.0;
        bool m_Running = false;
        bool m_Minimized = false;
        bool m_DeferLayerChanges = false;
    };
}
