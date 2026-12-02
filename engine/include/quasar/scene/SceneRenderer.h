#pragma once

/// \file
/// \brief Draws the entities of a scene with a renderer, in HDR, then turns the image into the colors of the screen.
/// \author Kurogenshi
/// \date 2026-11-19

#include <quasar/asset/AssetManager.h>
#include <quasar/core/Base.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Frustum.h>
#include <quasar/renderer/OcclusionCulling.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/api/TimestampQuery.h>
#include <quasar/renderer/effects/AmbientOcclusion.h>
#include <quasar/renderer/effects/AutoExposure.h>
#include <quasar/renderer/effects/FullscreenPass.h>
#include <quasar/renderer/effects/PostProcessing.h>
#include <quasar/renderer/lighting/FogHistory.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/lighting/ReflectionProbes.h>
#include <quasar/renderer/lighting/Shadows.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/components/IrradianceVolumeComponent.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

namespace Quasar
{
    /// @brief Settings of the light probes that a SceneRenderer bakes for a scene.
    struct LightProbeSettings
    {
        /// Lights a scene without an IrradianceVolumeComponent with an irradiance volume over the boxes of all its meshes,
        /// so that any scene, small or large, inside or outside, gets the light that surrounds its meshes without placing a
        /// box. See IrradianceVolume::Cover().
        bool AutomaticVolume = true;
        /// The distance between two probes of the automatic volume, in meters, longer in a scene too large for
        /// IrradianceVolume::MaxProbes.
        float Spacing = 2.0f;
        std::uint32_t Bounces = 2; ///< The bounces of the automatic volume, as IrradianceVolumeComponent::Bounces.
        /// The time given to the bake at each Render(), in milliseconds, on the processor or on the graphics card,
        /// whichever is longer. Each Render() bakes at least one probe, and 0 bakes all of them in one Render().
        float FrameBudget = 4.0f;

        /// @brief Compares all the settings.
        bool operator==(const LightProbeSettings&) const = default;
    };

    /// @brief Settings of the image of a SceneRenderer.
    struct SceneRendererSettings
    {
        glm::vec3 Background{0.1f};              ///< The color behind the entities without a sky, in sRGB as in a color picker.
        float Exposure = 1.0f;                   ///< The factor of the linear colors, applied before the tonemapping.
        Tonemapping Tonemap = Tonemapping::Aces; ///< How the colors above 1 are brought to the screen.
        /// The exposure that follows the brightness of the image, multiplied by Exposure. See AutoExposure.
        AutoExposureSettings AutoExposure{};
        ShadowSettings Shadows{};                    ///< The shadows of the directional light.
        AmbientOcclusionSettings AmbientOcclusion{}; ///< The darkening of the ambient light in corners and creases.
        FogVolumeSettings FogVolume{};               ///< The volume of the fog of the scene, if it has one.
        LightProbeSettings LightProbes{};            ///< The light probes baked for the scene.

        /// Skips the instances hidden behind the depth of the scene, such as the meshes behind a wall, in the lit pass.
        /// See OcclusionCulling.
        bool OcclusionCulling = true;

        /// Samples per pixel of the scene, which smooth the edges of the meshes (MSAA). 1 turns it off, and a value above
        /// GraphicsContext::GetMaxSamples() is lowered to it. If the framebuffer cannot be created with them, the
        /// previous samples are kept and set back here.
        std::uint32_t Samples = 4;
    };

    /// @brief What a SceneRenderer drew at its last Render().
    struct SceneRendererStatistics
    {
        std::uint32_t Objects = 0;        ///< The entities with a mesh and a material.
        std::uint32_t VisibleObjects = 0; ///< The ones that can be in the view of the camera, drawn into the image.
        std::uint32_t ShadowCasters = 0;  ///< The ones that cast shadows and can be in the view of the light, drawn into the shadow map.
        std::uint32_t Lights = 0;         ///< The point and spot lights.
        std::uint32_t VisibleLights = 0;  ///< The ones whose range can reach the view of the camera, sorted into its clusters.
        /// The light probes baked by this Render(): the probes of the irradiance volume, once per bounce, and the
        /// reflection probes, or 0 without a bake.
        std::uint32_t BakedProbes = 0;

        /// @brief Compares all the counts.
        bool operator==(const SceneRendererStatistics&) const = default;
    };

    /// @brief Draws the entities of a scene that have a TransformComponent and a MeshRendererComponent.
    ///
    /// The scene is drawn from any camera, such as the camera of the editor, or from its primary camera, as in the
    /// game. It is lit by its first DirectionalLightComponent, if it has one, and by all its PointLightComponent and
    /// SpotLightComponent, up to the maximums of the Renderer. The meshes cast shadows from the directional light, see
    /// ShadowSettings.
    ///
    /// The depth of the meshes whose pipeline tests and writes the depth with DepthCompare::Less, without blending, is
    /// first drawn alone, with the culling of the pipeline of each material. Their materials are then drawn with a copy
    /// of their pipeline that keeps only the pixels at that depth, so each pixel is lit once, by the mesh in front. Their
    /// vertex shaders must declare `invariant gl_Position;`, so both passes find the same depth. With
    /// SceneRendererSettings::AmbientOcclusion, an AmbientOcclusion computes from that depth how much ambient light
    /// reaches each pixel, which the shaders read from the Renderer. With SceneRendererSettings::OcclusionCulling, an
    /// OcclusionCulling then keeps, for the lit pass, only the instances that this depth does not hide, among the ones
    /// whose pipeline tests the depth with DepthCompare::Less or DepthCompare::LessOrEqual.
    ///
    /// The materials whose `AlphaCutoff` (float) is above 0, and whose pipeline is in the PipelineLibrary of the
    /// AssetManager with a PipelineDefinition::CutoutDepthShader, leave the pixels that they do not draw out of the
    /// shadows and of the depth, for example between the leaves of a tree.
    ///
    /// The scene is drawn in linear colors into a framebuffer of its own, of format FramebufferFormat::Rgba16F, of the
    /// size of the target and with SceneRendererSettings::Samples, cleared with SceneRendererSettings::Background. Its
    /// PostProcessStack then applies the post-processing effects and the tone mapping, converts the colors to sRGB and
    /// writes them over the whole first color attachment of the target, which must be of format Rgba8 or Rgba16F. Each
    /// view, such as a viewport of the editor, should have its own SceneRenderer, which keeps framebuffers of its size.
    class SceneRenderer
    {
    public:
        /// @brief Creates a scene renderer that draws with a renderer and gives the materials and the skies of the
        /// components from an asset manager, which must both outlive it.
        /// @return The scene renderer, or nullptr if the shaders of its shadows or of its tone mapping cannot be read from
        /// the engine resources, or if its framebuffers or its pipelines cannot be created. The reason is logged as an
        /// engine error.
        static Scope<SceneRenderer> Create(Renderer& renderer, AssetManager& assets, const SceneRendererSettings& settings = {});

        ~SceneRenderer() = default;

        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;
        SceneRenderer(SceneRenderer&&) = delete;
        SceneRenderer& operator=(SceneRenderer&&) = delete;

        /// @brief Draws a scene seen from a camera.
        ///
        /// The meshes that share a mesh and a material are drawn in one draw, and each mesh is placed once for the image
        /// and for the shadow map.
        ///
        /// The sky of the first SkyboxComponent that has a map is drawn behind the meshes, instead of the background
        /// color, and lights the scene: see SceneLights::Environment.
        ///
        /// The first IrradianceVolumeComponent and the ReflectionProbes::MaxProbes ReflectionProbeComponent of smallest
        /// boxes light the meshes with the light that surrounds them in the scene: see SceneLightProbes. Without an
        /// IrradianceVolumeComponent, LightProbeSettings::AutomaticVolume places a volume over the meshes, which keeps
        /// its grid while they stay inside its cells. The probes are baked from the first Render() that finds them, and
        /// again when they, their boxes or the grid change, or after BakeLightProbes(). A bake draws the scene around
        /// each probe, with all its meshes and lights and its sky, without the fog, so it is spread over several
        /// Render(), within LightProbeSettings::FrameBudget, while the meshes keep the previous bake. The reflection
        /// probes are baked at the end, in one Render(). The light probes do not follow the meshes and the lights that
        /// move after the bake.
        ///
        /// The fog of the first FogComponent hides the meshes and the sky, which it treats as endlessly far: see
        /// HeightFog. The background color, drawn without a sky, is not fogged. The volume of the fog blends each frame
        /// with the previous ones, in a FogHistory of the scene renderer: see SceneLights::FogHistory.
        ///
        /// Each step is a section of the profiler of the graphics context: "Light probes" when they are baked,
        /// "Gather and cull", "Sort and batch",
        /// "Shadows", "Depth prepass", "Ambient occlusion", "Occlusion culling", "Scene", "Sky", "Auto exposure" when it
        /// is enabled and "Post-processing", which holds a section for each effect. See FrameProfiler.
        /// @param scene The scene.
        /// @param camera The camera, whose viewport size should be the size of the target.
        /// @param target The framebuffer to draw into, or nullptr for the window.
        void Render(Scene& scene, const Camera& camera, Framebuffer* target = nullptr);

        /// @brief Draws a scene seen from its primary camera, at the place of its entity in the world.
        ///
        /// Without a primary camera, nothing is drawn and an engine error is logged, once until a primary camera is
        /// found again.
        void Render(Scene& scene, Framebuffer* target = nullptr);

        /// @brief Bakes the light probes of the scene again from the next Render(), and places the automatic volume
        /// again, for example after the meshes or the lights moved, or to draw another scene.
        void BakeLightProbes()
        {
            m_BakeRequested = true;
            m_AutomaticGrid.reset();
        }

        /// @brief Returns true while a bake of the light probes is spread over the next Render().
        bool IsBakingLightProbes() const { return m_Bake.has_value(); }

        /// @brief Returns the irradiance volume of the last bake that ended, or nullptr before it, or without an
        /// IrradianceVolumeComponent and without LightProbeSettings::AutomaticVolume.
        const IrradianceVolume* GetIrradianceVolume() const { return m_IrradianceVolume.get(); }

        /// @brief Returns the reflection probes baked for the scene, which hold none without a ReflectionProbeComponent.
        const ReflectionProbes& GetReflectionProbes() const { return *m_ReflectionProbes; }

        /// @brief Returns the auto exposure of the view, for example to reset it after a cut to another place. It follows
        /// the image only with SceneRendererSettings::AutoExposure, from the time between two Render(), and jumps to the
        /// brightness of the image at the first Render() where it is enabled.
        AutoExposure& GetAutoExposure() { return *m_AutoExposure; }

        /// @brief Returns the settings of the image.
        const SceneRendererSettings& GetSettings() const { return m_Settings; }

        /// @brief Replaces the settings of the image, used from the next Render().
        void SetSettings(const SceneRendererSettings& settings) { m_Settings = settings; }

        /// @brief Returns the post-processing effects applied to the image of the scene, to add, remove, enable or
        /// disable them.
        PostProcessStack& GetPostProcessing() const { return *m_PostProcessing; }

        /// @brief Returns the framebuffer where the scene is drawn in linear colors, before the post-processing. A Render()
        /// with other SceneRendererSettings::Samples replaces it, so it should not be kept.
        const Framebuffer& GetSceneFramebuffer() const { return *m_SceneFramebuffer; }

        /// @brief Returns the framebuffer where the depth of the scene is drawn from the directional light.
        const Framebuffer& GetShadowMap() const { return *m_ShadowMap; }

        /// @brief Returns the matrix that projected the world onto the shadow map at the last Render() with shadows. It
        /// moves only by whole pixels of the map, so that the shadows do not shimmer when the camera moves.
        const glm::mat4& GetShadowViewProjection() const { return m_ShadowViewProjection; }

        /// @brief Returns what the last Render() drew. The meshes whose box is out of the view of the camera are not
        /// drawn into the image, and the ones out of the view of the light are not drawn into the shadow map.
        const SceneRendererStatistics& GetStatistics() const { return m_Statistics; }

    private:
        struct Resources
        {
            Scope<PostProcessStack> PostProcessing;
            Scope<Framebuffer> SceneFramebuffer;
            Scope<Shader> ShadowShader;
            Scope<Pipeline> ShadowPipeline;
            std::array<Scope<Pipeline>, 3> DepthPipelines;
            Scope<Framebuffer> ShadowMap;
            Scope<Framebuffer> DepthPrepass;
            Scope<Quasar::AmbientOcclusion> AmbientOcclusion;
            Scope<Shader> SkyShader;
            Scope<Pipeline> SkyPipeline;
            Scope<FullscreenPass> SkyPass;
            Scope<Quasar::FogHistory> FogHistory;
            Scope<Quasar::OcclusionCulling> OcclusionCulling;
            Scope<Quasar::ReflectionProbes> ReflectionProbes;
            Scope<Shader> VisibilityShader;
            Scope<Pipeline> VisibilityPipeline;
            Scope<Framebuffer> ProbeRadiance;
            Scope<Framebuffer> ProbeVisibility;
            Scope<Framebuffer> ReflectionRadiance;
            Scope<Quasar::AutoExposure> AutoExposure;
        };

        struct IrradianceSetup
        {
            BoundingBox Bounds;
            IrradianceVolumeComponent Settings;

            bool operator==(const IrradianceSetup&) const = default;
        };

        struct ProbeSetup
        {
            std::optional<IrradianceSetup> Irradiance;
            std::vector<ReflectionProbe> Reflections;

            bool operator==(const ProbeSetup&) const = default;
        };

        struct AutomaticGrid
        {
            float Spacing = 0.0f;
            IrradianceGrid Grid;
        };

        struct ProbeBake
        {
            std::uint32_t Bounce = 0;
            std::uint32_t Probe = 0;
        };

        enum class DrawPasses : std::uint8_t
        {
            Scene,
            SceneAndShadow,
            Shadow
        };

        struct DrawKey
        {
            const Quasar::Pipeline* Pipeline = nullptr;
            Quasar::Material* Material = nullptr;
            const Quasar::Mesh* Mesh = nullptr;
            DrawPasses Passes = DrawPasses::Scene;
            std::uint32_t Item = 0;
        };

        struct Batch
        {
            const Quasar::Mesh* Mesh = nullptr;
            Quasar::Material* Material = nullptr;
            Pipeline* Depth = nullptr;
            PlacedObject First;
            std::uint32_t Count = 0;
        };

        SceneRenderer(Renderer& renderer, AssetManager& assets, Resources resources, const SceneRendererSettings& settings);

        bool GatherLights(Scene& scene);
        void GatherSky(Scene& scene);
        void GatherFog(Scene& scene);
        void GatherDrawList(Scene& scene, const Frustum* view, const std::optional<Frustum>& light);
        void CullLights(const Frustum& view);
        void BuildBatches();
        static void AddToBatches(std::vector<Batch>& batches, const Batch& object);
        Pipeline* GetCutoutDepth(const Material& material, CullMode culling) const;
        DirectionalShadow RenderShadows(const ShadowCamera& shadow);
        void PrepareSceneFramebuffer(glm::uvec2 size);
        void RenderDepthPrepass(const Camera& camera);
        Pipeline* GetPrepassDepth(const Material& material) const;
        Pipeline* GetShadingPipeline(const Pipeline& pipeline);
        void CullOccludedBatches(const Camera& camera);
        ProbeSetup GatherProbes(Scene& scene);
        std::optional<IrradianceSetup> PlaceAutomaticVolume(Scene& scene);
        void UpdateProbes(Scene& scene);
        void BakeProbes(Scene& scene, ProbeBake& bake);
        bool BakeIrradiance(const IrradianceSetup& setup, SceneLights& lights, ProbeBake& bake);
        void CaptureIrradiance(IrradianceVolume& volume, std::uint32_t probe, const SceneLights& lights);
        std::uint32_t GetBakeLimit();
        void RenderCapture(const Camera& camera, Framebuffer& target, const SceneLights& lights);
        void RenderVisibility(const Camera& camera);
        void RenderSky(const Camera& camera, const SceneEnvironment& sky, Framebuffer& target);

        Renderer* m_Renderer;
        AssetManager* m_Assets;
        SceneRendererSettings m_Settings;
        Scope<PostProcessStack> m_PostProcessing;
        Scope<Framebuffer> m_SceneFramebuffer;
        Scope<Shader> m_ShadowShader;
        Scope<Pipeline> m_ShadowPipeline;
        std::array<Scope<Pipeline>, 3> m_DepthPipelines;
        Scope<Framebuffer> m_ShadowMap;
        Scope<Framebuffer> m_DepthPrepass;
        Scope<AmbientOcclusion> m_AmbientOcclusion;
        Scope<FogHistory> m_FogHistory;
        Scope<Quasar::OcclusionCulling> m_OcclusionCulling;
        Scope<IrradianceVolume> m_IrradianceVolume;
        Scope<IrradianceVolume> m_BakingVolume;
        Scope<ReflectionProbes> m_ReflectionProbes;
        Scope<Shader> m_VisibilityShader;
        Scope<Pipeline> m_VisibilityPipeline;
        Scope<Framebuffer> m_ProbeRadiance;
        Scope<Framebuffer> m_ProbeVisibility;
        Scope<Framebuffer> m_ReflectionRadiance;
        Scope<Quasar::AutoExposure> m_AutoExposure;
        std::optional<std::chrono::steady_clock::time_point> m_LastExposure;
        ProbeSetup m_BakedProbes;
        bool m_BakeRequested = false;
        std::uint32_t m_BakedProbeCount = 0;
        std::optional<ProbeBake> m_Bake;
        std::optional<AutomaticGrid> m_AutomaticGrid;
        Scope<TimestampQuery> m_BakeStart;
        Scope<TimestampQuery> m_BakeEnd;
        std::uint32_t m_MeasuredProbes = 0;
        double m_MeasuredCpuMilliseconds = 0.0;
        double m_BakeProbesPerFrame = 1.0;
        std::vector<Scope<Pipeline>> m_ShadingPipelines;
        Scope<Shader> m_SkyShader;
        Scope<Pipeline> m_SkyPipeline;
        Scope<FullscreenPass> m_SkyPass;
        SceneLights m_Lights;
        std::vector<glm::mat4> m_DrawList;
        std::vector<DrawKey> m_DrawOrder;
        std::vector<Batch> m_SceneBatches;
        std::vector<Batch> m_PrepassBatches;
        std::vector<Batch> m_ShadowBatches;
        std::vector<OcclusionGroup> m_OcclusionGroups;
        std::vector<std::uint32_t> m_BatchGroups;
        glm::mat4 m_ShadowViewProjection{1.0f};
        SceneRendererStatistics m_Statistics;
        bool m_ReportedNoCamera = false;
    };
}
