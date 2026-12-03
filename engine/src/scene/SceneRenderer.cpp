#include <quasar/scene/SceneRenderer.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Color.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/Frustum.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/effects/FullscreenPass.h>
#include <quasar/renderer/lighting/Fog.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/components/CameraComponent.h>
#include <quasar/scene/components/DirectionalLightComponent.h>
#include <quasar/scene/components/FogComponent.h>
#include <quasar/scene/components/IrradianceVolumeComponent.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/PointLightComponent.h>
#include <quasar/scene/components/ReflectionProbeComponent.h>
#include <quasar/scene/components/RelationshipComponent.h>
#include <quasar/scene/components/SkyboxComponent.h>
#include <quasar/scene/components/SpotLightComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t NoGroup = std::numeric_limits<std::uint32_t>::max();
        constexpr std::uint32_t ProbeCaptureSize = 32;
        constexpr float ProbeNear = 0.05f;
        constexpr float ProbeFar = 1000.0f;
        constexpr float MaxExposureStep = 0.25f;

        BoundingBox GetEntityBox(const Entity& entity)
        {
            const TransformComponent world = entity.GetWorldTransform();
            const glm::vec3 half = glm::abs(world.Scale) * 0.5f;
            return {.Min = world.Position - half, .Max = world.Position + half};
        }

        BoundingBox Merge(const BoundingBox& first, const BoundingBox& second)
        {
            return {.Min = glm::min(first.Min, second.Min), .Max = glm::max(first.Max, second.Max)};
        }

        bool Contains(const BoundingBox& outer, const BoundingBox& inner)
        {
            return glm::all(glm::lessThanEqual(outer.Min, inner.Min)) && glm::all(glm::lessThanEqual(inner.Max, outer.Max));
        }

        BoundingBox Grow(const BoundingBox& box, const glm::vec3& margin)
        {
            return {.Min = box.Min - margin, .Max = box.Max + margin};
        }

        glm::vec3 GetCellSize(const IrradianceGrid& grid)
        {
            return (grid.Cells.Max - grid.Cells.Min) / glm::vec3(grid.Resolution);
        }

        float GetVolume(const BoundingBox& box)
        {
            const glm::vec3 size = box.Max - box.Min;
            return size.x * size.y * size.z;
        }

        bool IsPrepassed(const PipelineSpecification& pipeline)
        {
            return pipeline.DepthTest && pipeline.DepthWrite && pipeline.Compare == DepthCompare::Less && pipeline.Blending == BlendMode::None;
        }

        template <typename T>
        class RecentAssets
        {
        public:
            explicit RecentAssets(AssetManager& assets) : m_Assets(&assets) {}

            T* Get(AssetHandle<T> handle)
            {
                for (const auto& [recent, material] : m_Recent)
                {
                    if (recent == handle)
                    {
                        return material;
                    }
                }
                T* asset = m_Assets->Get(handle);
                m_Recent.at(m_Next) = {handle, asset};
                m_Next = (m_Next + 1) % m_Recent.size();
                return asset;
            }

        private:
            AssetManager* m_Assets;
            std::array<std::pair<AssetHandle<T>, T*>, 8> m_Recent{};
            std::size_t m_Next = 0;
        };
    }

    SceneRenderer::SceneRenderer(Renderer& renderer, AssetManager& assets, Resources resources, const SceneRendererSettings& settings)
        : m_Renderer(&renderer), m_Assets(&assets), m_Settings(settings), m_PostProcessing(std::move(resources.PostProcessing)),
          m_SceneFramebuffer(std::move(resources.SceneFramebuffer)), m_ShadowShader(std::move(resources.ShadowShader)),
          m_ShadowPipeline(std::move(resources.ShadowPipeline)), m_DepthPipelines(std::move(resources.DepthPipelines)),
          m_ShadowMap(std::move(resources.ShadowMap)), m_DepthPrepass(std::move(resources.DepthPrepass)),
          m_AmbientOcclusion(std::move(resources.AmbientOcclusion)), m_FogHistory(std::move(resources.FogHistory)),
          m_OcclusionCulling(std::move(resources.OcclusionCulling)), m_ReflectionProbes(std::move(resources.ReflectionProbes)),
          m_VisibilityShader(std::move(resources.VisibilityShader)), m_VisibilityPipeline(std::move(resources.VisibilityPipeline)),
          m_ProbeRadiance(std::move(resources.ProbeRadiance)), m_ProbeVisibility(std::move(resources.ProbeVisibility)),
          m_ReflectionRadiance(std::move(resources.ReflectionRadiance)), m_AutoExposure(std::move(resources.AutoExposure)),
          m_SkyShader(std::move(resources.SkyShader)), m_SkyPipeline(std::move(resources.SkyPipeline)), m_SkyPass(std::move(resources.SkyPass))
    {
    }

    Scope<SceneRenderer> SceneRenderer::Create(Renderer& renderer, AssetManager& assets, const SceneRendererSettings& settings)
    {
        GraphicsContext& context = renderer.GetContext();
        Resources resources;
        resources.PostProcessing = PostProcessStack::Create(context);
        resources.ShadowShader = LoadEngineShader(context, "ShadowDepth");
        if (resources.ShadowShader != nullptr)
        {
            resources.ShadowPipeline = context.CreatePipeline({.Shader = resources.ShadowShader.get(), .Culling = CullMode::None});
            for (const CullMode culling : {CullMode::None, CullMode::Back, CullMode::Front})
            {
                resources.DepthPipelines.at(static_cast<std::size_t>(culling)) =
                    context.CreatePipeline({.Shader = resources.ShadowShader.get(), .Culling = culling});
            }
        }
        resources.SkyShader = LoadEngineShader(context, "Skybox");
        if (resources.SkyShader != nullptr)
        {
            resources.SkyPipeline = context.CreatePipeline(
                {.Shader = resources.SkyShader.get(), .DepthWrite = false, .Compare = DepthCompare::LessOrEqual, .Culling = CullMode::None});
        }
        resources.SkyPass = FullscreenPass::Create(context);
        resources.SceneFramebuffer =
            context.CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {FramebufferFormat::Rgba16F, FramebufferFormat::Depth32F}});
        resources.ShadowMap = context.CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {FramebufferFormat::Depth32F}});
        resources.DepthPrepass = context.CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {FramebufferFormat::Depth32F}});
        resources.AmbientOcclusion = AmbientOcclusion::Create(context);
        resources.FogHistory = FogHistory::Create(context);
        resources.OcclusionCulling = OcclusionCulling::Create(context);
        resources.ReflectionProbes = ReflectionProbes::Create(context);
        resources.AutoExposure = AutoExposure::Create(context);
        resources.VisibilityShader = LoadEngineShader(context, "ProbeVisibility");
        if (resources.VisibilityShader != nullptr)
        {
            resources.VisibilityPipeline = context.CreatePipeline({.Shader = resources.VisibilityShader.get(), .Culling = CullMode::None});
        }
        resources.ProbeRadiance = context.CreateFramebuffer(
            {.Width = ProbeCaptureSize, .Height = ProbeCaptureSize, .Attachments = {FramebufferFormat::Rgba16F, FramebufferFormat::Depth32F}});
        resources.ProbeVisibility = context.CreateFramebuffer(
            {.Width = ProbeCaptureSize, .Height = ProbeCaptureSize, .Attachments = {FramebufferFormat::Red8, FramebufferFormat::Depth32F}});
        resources.ReflectionRadiance = context.CreateFramebuffer(
            {.Width = ReflectionProbes::Size, .Height = ReflectionProbes::Size, .Attachments = {FramebufferFormat::Rgba16F, FramebufferFormat::Depth32F}});
        const bool depthPipelines = std::ranges::all_of(resources.DepthPipelines, [](const Scope<Pipeline>& pipeline) { return pipeline != nullptr; });
        if (resources.PostProcessing == nullptr || resources.ShadowPipeline == nullptr || !depthPipelines || resources.SkyPipeline == nullptr ||
            resources.SkyPass == nullptr || resources.SceneFramebuffer == nullptr || resources.ShadowMap == nullptr || resources.DepthPrepass == nullptr ||
            resources.AmbientOcclusion == nullptr || resources.FogHistory == nullptr || resources.OcclusionCulling == nullptr ||
            resources.ReflectionProbes == nullptr || resources.VisibilityPipeline == nullptr || resources.ProbeRadiance == nullptr ||
            resources.ProbeVisibility == nullptr || resources.ReflectionRadiance == nullptr || resources.AutoExposure == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create a scene renderer: its post-processing, its pipelines or its framebuffers cannot be created");
            return nullptr;
        }
        return Scope<SceneRenderer>(new SceneRenderer(renderer, assets, std::move(resources), settings));
    }

    bool SceneRenderer::GatherLights(Scene& scene)
    {
        bool castShadows = false;
        m_Lights.Directional.reset();
        m_Lights.Shadow = {};
        m_Lights.AmbientOcclusion = {};
        m_Lights.Points.clear();
        m_Lights.Spots.clear();
        auto directionals = scene.GetRegistry().view<DirectionalLightComponent>();
        if (directionals.begin() != directionals.end())
        {
            const Entity entity(*directionals.begin(), &scene);
            const DirectionalLightComponent& light = entity.Get<DirectionalLightComponent>();
            castShadows = light.CastShadows;
            m_Lights.Directional = DirectionalLight{
                .Direction = entity.GetWorldTransform().GetForward(), .Color = light.Color, .Intensity = light.Intensity, .Ambient = light.Ambient};
        }

        scene.ForEach<PointLightComponent>(
            [this](Entity entity, const PointLightComponent& light) {
                m_Lights.Points.push_back(
                    {.Position = glm::vec3(entity.GetWorldMatrix()[3]), .Color = light.Color, .Intensity = light.Intensity, .Range = light.Range});
            });
        scene.ForEach<SpotLightComponent>(
            [this](Entity entity, const SpotLightComponent& light)
            {
                const TransformComponent world = entity.GetWorldTransform();
                m_Lights.Spots.push_back({.Position = world.Position,
                                          .Direction = world.GetForward(),
                                          .Color = light.Color,
                                          .Intensity = light.Intensity,
                                          .Range = light.Range,
                                          .InnerAngle = light.InnerAngle,
                                          .OuterAngle = light.OuterAngle});
            });
        return castShadows;
    }

    void SceneRenderer::GatherSky(Scene& scene)
    {
        m_Lights.Environment = {};
        for (const auto [handle, sky] : scene.GetRegistry().view<SkyboxComponent>().each())
        {
            if (Environment* environment = m_Assets->Get(sky.Map); environment != nullptr)
            {
                const glm::mat4 rotation = glm::mat4_cast(Entity(handle, &scene).GetWorldTransform().Rotation);
                m_Lights.Environment = {.Map = environment, .Intensity = sky.Intensity, .WorldToEnvironment = glm::transpose(rotation)};
                return;
            }
        }
    }

    void SceneRenderer::GatherFog(Scene& scene)
    {
        m_Lights.Fog.reset();
        m_Lights.FogHistory = m_FogHistory.get();
        auto fogs = scene.GetRegistry().view<FogComponent>();
        if (fogs.begin() != fogs.end())
        {
            const Entity entity(*fogs.begin(), &scene);
            const FogComponent& fog = entity.Get<FogComponent>();
            m_Lights.Fog = HeightFog{.Color = fog.Color,
                                     .Density = fog.Density,
                                     .Height = entity.GetWorldTransform().Position.y,
                                     .Falloff = fog.Falloff,
                                     .MaxOpacity = fog.MaxOpacity,
                                     .SunScattering = fog.SunScattering,
                                     .Anisotropy = fog.Anisotropy,
                                     .VolumeDistance = m_Settings.FogVolume.Enabled ? m_Settings.FogVolume.Distance : 0.0f};
        }
    }

    SceneRenderer::ProbeSetup SceneRenderer::GatherProbes(Scene& scene)
    {
        ProbeSetup setup;
        scene.ForEach<IrradianceVolumeComponent>(
            [&setup](Entity entity, const IrradianceVolumeComponent& volume)
            {
                if (!setup.Irradiance)
                {
                    setup.Irradiance = IrradianceSetup{.Bounds = GetEntityBox(entity), .Settings = volume};
                }
            });
        if (!setup.Irradiance && m_Settings.LightProbes.AutomaticVolume)
        {
            setup.Irradiance = PlaceAutomaticVolume(scene);
        }
        scene.ForEach<ReflectionProbeComponent>(
            [&setup](Entity entity, const ReflectionProbeComponent& probe)
            {
                setup.Reflections.push_back({.Position = entity.GetWorldTransform().Position,
                                             .Box = GetEntityBox(entity),
                                             .BlendDistance = probe.BlendDistance,
                                             .Intensity = probe.Intensity});
            });
        std::ranges::stable_sort(setup.Reflections, std::less<>(), [](const ReflectionProbe& probe) { return GetVolume(probe.Box); });
        if (setup.Reflections.size() > ReflectionProbes::MaxProbes)
        {
            setup.Reflections.resize(ReflectionProbes::MaxProbes);
        }
        return setup;
    }

    std::optional<SceneRenderer::IrradianceSetup> SceneRenderer::PlaceAutomaticVolume(Scene& scene)
    {
        std::optional<BoundingBox> meshes;
        RecentAssets<Mesh> found(*m_Assets);
        scene.ForEach<MeshRendererComponent>(
            [&meshes, &found](Entity entity, const MeshRendererComponent& renderer)
            {
                const Mesh* mesh = found.Get(renderer.Mesh);
                if (mesh == nullptr || !mesh->GetBounds())
                {
                    return;
                }
                const BoundingBox box = mesh->GetBounds()->Transformed(entity.GetWorldMatrix());
                meshes = meshes ? Merge(*meshes, box) : box;
            });
        if (!meshes)
        {
            m_AutomaticGrid.reset();
            return std::nullopt;
        }
        const float spacing = m_Settings.LightProbes.Spacing;
        const IrradianceGrid fitted = IrradianceVolume::Cover(*meshes, spacing);
        if (!m_AutomaticGrid || m_AutomaticGrid->Spacing != spacing || !Contains(m_AutomaticGrid->Grid.Cells, *meshes) ||
            !Contains(Grow(fitted.Cells, GetCellSize(m_AutomaticGrid->Grid)), m_AutomaticGrid->Grid.Cells))
        {
            m_AutomaticGrid = AutomaticGrid{.Spacing = spacing, .Grid = fitted};
        }
        return IrradianceSetup{.Bounds = m_AutomaticGrid->Grid.Bounds,
                               .Settings = {.Resolution = m_AutomaticGrid->Grid.Resolution, .Bounces = m_Settings.LightProbes.Bounces}};
    }

    void SceneRenderer::UpdateProbes(Scene& scene)
    {
        if (ProbeSetup setup = GatherProbes(scene); m_BakeRequested || setup != m_BakedProbes)
        {
            m_BakedProbes = std::move(setup);
            m_BakeRequested = false;
            m_Bake = ProbeBake{};
            m_BakeProbesPerFrame = 1.0;
            if (m_BakeStart == nullptr)
            {
                m_BakeStart = m_Renderer->GetContext().CreateTimestampQuery();
                m_BakeEnd = m_Renderer->GetContext().CreateTimestampQuery();
            }
        }
        if (m_Bake)
        {
            const ProfilerSection section(&m_Renderer->GetContext().GetProfiler(), "Light probes");
            BakeProbes(scene, *m_Bake);
        }
    }

    void SceneRenderer::BakeProbes(Scene& scene, ProbeBake& bake)
    {
        const ProbeSetup& setup = m_BakedProbes;
        if (!setup.Irradiance)
        {
            m_IrradianceVolume.reset();
            m_BakingVolume.reset();
        }
        std::optional<BoundingBox> bounds = setup.Irradiance ? std::optional(setup.Irradiance->Bounds) : std::nullopt;
        for (const ReflectionProbe& probe : setup.Reflections)
        {
            bounds = bounds ? Merge(*bounds, probe.Box) : probe.Box;
        }
        if (!bounds)
        {
            m_ReflectionProbes->Clear();
            m_Bake.reset();
            return;
        }

        const bool castShadows = GatherLights(scene);
        GatherSky(scene);
        std::optional<ShadowCamera> shadow;
        if (castShadows && m_Settings.Shadows.Enabled && m_Lights.Directional)
        {
            shadow = ComputeShadowCamera(*bounds, m_Lights.Directional->Direction, m_Settings.Shadows);
        }
        GatherDrawList(scene, nullptr, shadow ? std::optional(Frustum::FromViewProjection(shadow->View.GetViewProjection())) : std::nullopt);
        BuildBatches();
        if (shadow)
        {
            m_Lights.Shadow = RenderShadows(*shadow);
        }

        SceneLights lights = m_Lights;
        lights.Fog.reset();
        lights.FogHistory = nullptr;
        lights.AmbientOcclusion = {};
        lights.Probes = {};
        if (setup.Irradiance && !BakeIrradiance(*setup.Irradiance, lights, bake))
        {
            return;
        }
        lights.Probes.Irradiance = m_IrradianceVolume.get();
        m_ReflectionProbes->Clear();
        for (std::size_t index = 0; index < setup.Reflections.size(); ++index)
        {
            const ReflectionProbe& probe = setup.Reflections[index];
            m_ReflectionProbes->BeginCapture();
            for (std::uint32_t face = 0; face < 6; ++face)
            {
                const Camera camera = Camera::ForCubeFace(face, probe.Position, ProbeNear, ProbeFar);
                RenderCapture(camera, *m_ReflectionRadiance, lights);
                m_ReflectionProbes->AddFace(face, *m_ReflectionRadiance, camera);
            }
            m_ReflectionProbes->EndCapture(static_cast<std::uint32_t>(index), probe);
            ++m_BakedProbeCount;
        }
        m_Bake.reset();
    }

    bool SceneRenderer::BakeIrradiance(const IrradianceSetup& setup, SceneLights& lights, ProbeBake& bake)
    {
        if (bake.Bounce == 0 && bake.Probe == 0)
        {
            if (m_BakingVolume == nullptr || m_BakingVolume->GetBounds() != setup.Bounds || m_BakingVolume->GetResolution() != setup.Settings.Resolution)
            {
                m_BakingVolume = IrradianceVolume::Create(m_Renderer->GetContext(), setup.Bounds, setup.Settings.Resolution);
                if (m_BakingVolume == nullptr)
                {
                    m_IrradianceVolume.reset();
                    return true;
                }
            }
            m_BakingVolume->BeginCapture();
            m_BakingVolume->EndCapture();
        }
        IrradianceVolume& volume = *m_BakingVolume;
        lights.Probes.Irradiance = &volume;
        const std::uint32_t bounces = std::max(setup.Settings.Bounces, 1U);
        const std::uint32_t limit = GetBakeLimit();
        const auto budget = static_cast<double>(m_Settings.LightProbes.FrameBudget);
        const auto start = std::chrono::steady_clock::now();
        const auto elapsed = [&start] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
        const bool measured = m_MeasuredProbes == 0 && m_BakeStart != nullptr && m_BakeEnd != nullptr;
        if (measured)
        {
            m_BakeStart->Record();
        }
        std::uint32_t baked = 0;
        bool finished = false;
        while (!finished && baked < limit && (baked == 0 || budget <= 0.0 || elapsed() < budget))
        {
            if (bake.Probe == 0)
            {
                volume.BeginCapture();
            }
            CaptureIrradiance(volume, bake.Probe, lights);
            ++baked;
            if (++bake.Probe == volume.GetProbeCount())
            {
                volume.EndCapture();
                bake.Probe = 0;
                finished = ++bake.Bounce == bounces;
            }
        }
        if (measured)
        {
            m_BakeEnd->Record();
            m_MeasuredProbes = baked;
            m_MeasuredCpuMilliseconds = elapsed();
        }
        m_BakedProbeCount += baked;
        if (finished)
        {
            std::swap(m_IrradianceVolume, m_BakingVolume);
        }
        return finished;
    }

    void SceneRenderer::CaptureIrradiance(IrradianceVolume& volume, std::uint32_t probe, const SceneLights& lights)
    {
        for (std::uint32_t face = 0; face < 6; ++face)
        {
            const Camera camera = Camera::ForCubeFace(face, volume.GetProbePosition(probe), ProbeNear, ProbeFar);
            RenderCapture(camera, *m_ProbeRadiance, lights);
            RenderVisibility(camera);
            volume.AddFace(probe, face, *m_ProbeRadiance, *m_ProbeVisibility, camera.GetViewProjection());
        }
    }

    std::uint32_t SceneRenderer::GetBakeLimit()
    {
        const auto budget = static_cast<double>(m_Settings.LightProbes.FrameBudget);
        if (budget <= 0.0)
        {
            return std::numeric_limits<std::uint32_t>::max();
        }
        if (m_MeasuredProbes > 0)
        {
            const std::optional<std::uint64_t> begin = m_BakeStart->GetNanoseconds();
            const std::optional<std::uint64_t> end = m_BakeEnd->GetNanoseconds();
            if (begin && end)
            {
                const double gpuMilliseconds = static_cast<double>(*end - std::min(*begin, *end)) * 1e-6;
                const double perProbe = std::max(gpuMilliseconds, m_MeasuredCpuMilliseconds) / m_MeasuredProbes;
                m_BakeProbesPerFrame =
                    perProbe > 0.0 ? std::clamp(budget / perProbe, 1.0, double{IrradianceVolume::MaxProbes}) : double{IrradianceVolume::MaxProbes};
                m_MeasuredProbes = 0;
            }
        }
        return static_cast<std::uint32_t>(m_BakeProbesPerFrame);
    }

    void SceneRenderer::RenderCapture(const Camera& camera, Framebuffer& target, const SceneLights& lights)
    {
        target.ClearColor(0, glm::vec4(SrgbToLinear(m_Settings.Background), 1.0f));
        target.ClearDepthStencil();
        m_Renderer->BeginScene(camera, &target, lights);
        for (const Batch& batch : m_SceneBatches)
        {
            m_Renderer->Submit(*batch.Mesh, *batch.Material, batch.First, batch.Count);
        }
        m_Renderer->EndScene();
        if (lights.Environment.Map != nullptr)
        {
            RenderSky(camera, lights.Environment, target);
        }
    }

    void SceneRenderer::RenderVisibility(const Camera& camera)
    {
        m_ProbeVisibility->ClearColor(0, glm::vec4(1.0f));
        m_ProbeVisibility->ClearDepthStencil();
        m_Renderer->BeginScene(camera, m_ProbeVisibility.get(), SceneLights{.Directional = std::nullopt});
        for (const Batch& batch : m_SceneBatches)
        {
            m_VisibilityShader->SetInt("u_TwoSided", batch.Material->GetSpecification().Pipeline->GetSpecification().Culling == CullMode::None ? 1 : 0);
            m_Renderer->Submit(*batch.Mesh, *m_VisibilityPipeline, batch.First, batch.Count);
        }
        m_Renderer->EndScene();
    }

    void SceneRenderer::RenderSky(const Camera& camera, const SceneEnvironment& sky, Framebuffer& target)
    {
        const ProfilerSection section(&m_Renderer->GetContext().GetProfiler(), "Sky");
        const glm::mat4 viewRotation(glm::mat3(camera.GetView()));
        m_SkyShader->SetMat4("u_ClipToSky", sky.WorldToEnvironment * glm::inverse(camera.GetProjection() * viewRotation));
        m_SkyShader->SetFloat("u_Intensity", sky.Intensity);
        sky.Map->GetSky().Bind(0);
        m_SkyPass->Draw(*m_SkyPipeline, &target);
    }

    void SceneRenderer::GatherDrawList(Scene& scene, const Frustum* view, const std::optional<Frustum>& light)
    {
        m_DrawList.clear();
        m_DrawOrder.clear();
        m_Statistics = {};
        RecentAssets<Material> materials(*m_Assets);
        RecentAssets<Mesh> meshes(*m_Assets);
        scene.ForEach<TransformComponent, MeshRendererComponent, RelationshipComponent>(
            [this, &view, &light, &materials, &meshes](Entity entity, const TransformComponent& transform, const MeshRendererComponent& renderer,
                                                       const RelationshipComponent& relationship)
            {
                const Mesh* mesh = meshes.Get(renderer.Mesh);
                Material* material = mesh != nullptr ? materials.Get(renderer.Material) : nullptr;
                if (material == nullptr)
                {
                    return;
                }
                ++m_Statistics.Objects;
                const glm::mat4 world = relationship.Parent.IsValid() ? entity.GetWorldMatrix() : transform.GetMatrix();
                const std::optional<BoundingBox>& bounds = mesh->GetBounds();
                const std::optional<BoundingBox> box = bounds ? std::optional(bounds->Transformed(world)) : std::nullopt;
                const auto canSee = [&box](const Frustum& frustum) { return !box || frustum.Intersects(*box); };
                const bool visible = view == nullptr || canSee(*view);
                const bool castsShadow = renderer.CastShadows && light && canSee(*light);
                if (!visible && !castsShadow)
                {
                    return;
                }
                DrawPasses passes = DrawPasses::SceneAndShadow;
                if (!castsShadow)
                {
                    passes = DrawPasses::Scene;
                }
                else if (!visible)
                {
                    passes = DrawPasses::Shadow;
                }
                m_DrawOrder.push_back({.Pipeline = material->GetSpecification().Pipeline,
                                       .Material = material,
                                       .Mesh = mesh,
                                       .Passes = passes,
                                       .Item = static_cast<std::uint32_t>(m_DrawList.size())});
                m_DrawList.push_back(world);
            });
    }

    void SceneRenderer::CullLights(const Frustum& view)
    {
        const auto hidden = [&view](const glm::vec3& position, float range)
        { return !view.Intersects({.Min = position - glm::vec3(range), .Max = position + glm::vec3(range)}); };
        m_Statistics.Lights = static_cast<std::uint32_t>(m_Lights.Points.size() + m_Lights.Spots.size());
        std::erase_if(m_Lights.Points, [&hidden](const PointLight& light) { return hidden(light.Position, light.Range); });
        std::erase_if(m_Lights.Spots, [&hidden](const SpotLight& light) { return hidden(light.Position, light.Range); });
        m_Statistics.VisibleLights = static_cast<std::uint32_t>(m_Lights.Points.size() + m_Lights.Spots.size());
    }

    void SceneRenderer::BuildBatches()
    {
        const std::less<> before;
        std::ranges::sort(m_DrawOrder,
                          [&before](const DrawKey& first, const DrawKey& second)
                          {
                              if (first.Pipeline != second.Pipeline)
                              {
                                  return before(first.Pipeline, second.Pipeline);
                              }
                              if (first.Material != second.Material)
                              {
                                  return before(first.Material, second.Material);
                              }
                              if (first.Mesh != second.Mesh)
                              {
                                  return before(first.Mesh, second.Mesh);
                              }
                              return first.Passes < second.Passes;
                          });

        m_SceneBatches.clear();
        m_PrepassBatches.clear();
        m_ShadowBatches.clear();
        const Material* lastMaterial = nullptr;
        bool cutout = false;
        Pipeline* depth = nullptr;
        for (const DrawKey& key : m_DrawOrder)
        {
            if (key.Material != lastMaterial)
            {
                lastMaterial = key.Material;
                cutout = GetCutoutDepth(*key.Material, CullMode::None) != nullptr;
                depth = GetPrepassDepth(*key.Material);
            }
            const std::optional<PlacedObject> object = m_Renderer->PlaceObject(m_DrawList[key.Item]);
            if (!object)
            {
                continue;
            }
            if (key.Passes != DrawPasses::Shadow)
            {
                AddToBatches(m_SceneBatches, {.Mesh = key.Mesh, .Material = key.Material, .First = *object, .Count = 1});
                if (depth != nullptr)
                {
                    AddToBatches(m_PrepassBatches,
                                 {.Mesh = key.Mesh, .Material = cutout ? key.Material : nullptr, .Depth = depth, .First = *object, .Count = 1});
                }
                ++m_Statistics.VisibleObjects;
            }
            if (key.Passes != DrawPasses::Scene)
            {
                AddToBatches(m_ShadowBatches, {.Mesh = key.Mesh, .Material = cutout ? key.Material : nullptr, .First = *object, .Count = 1});
                ++m_Statistics.ShadowCasters;
            }
        }
    }

    Pipeline* SceneRenderer::GetCutoutDepth(const Material& material, CullMode culling) const
    {
        if (material.GetFloat("AlphaCutoff").value_or(0.0f) <= 0.0f)
        {
            return nullptr;
        }
        return m_Assets->GetPipelines().GetCutoutDepth(*material.GetSpecification().Pipeline, culling);
    }

    void SceneRenderer::AddToBatches(std::vector<Batch>& batches, const Batch& object)
    {
        if (!batches.empty())
        {
            Batch& last = batches.back();
            if (last.Mesh == object.Mesh && last.Material == object.Material && last.Depth == object.Depth &&
                last.First.Index + last.Count == object.First.Index)
            {
                ++last.Count;
                return;
            }
        }
        batches.push_back(object);
    }

    void SceneRenderer::Render(Scene& scene, const Camera& camera, Framebuffer* target)
    {
        FrameProfiler* profiler = &m_Renderer->GetContext().GetProfiler();
        UpdateProbes(scene);
        std::optional<ShadowCamera> shadow;
        {
            const ProfilerSection section(profiler, "Gather and cull");
            if (GatherLights(scene) && m_Settings.Shadows.Enabled && m_Lights.Directional)
            {
                shadow = ComputeShadowCamera(camera, m_Lights.Directional->Direction, m_Settings.Shadows);
            }
            const Frustum view = Frustum::FromViewProjection(camera.GetViewProjection());
            GatherDrawList(scene, &view, shadow ? std::optional(Frustum::FromViewProjection(shadow->View.GetViewProjection())) : std::nullopt);
            m_Statistics.BakedProbes = std::exchange(m_BakedProbeCount, 0);
            m_Lights.Probes = {.Irradiance = m_IrradianceVolume != nullptr && m_IrradianceVolume->IsBaked() ? m_IrradianceVolume.get() : nullptr,
                               .Reflections = m_ReflectionProbes->GetProbes().empty() ? nullptr : m_ReflectionProbes.get()};
            CullLights(view);
            GatherSky(scene);
            GatherFog(scene);
        }
        {
            const ProfilerSection section(profiler, "Sort and batch");
            BuildBatches();
        }
        if (shadow)
        {
            m_Lights.Shadow = RenderShadows(*shadow);
        }

        const glm::uvec2 size =
            target != nullptr ? glm::uvec2(target->GetSpecification().Width, target->GetSpecification().Height) : m_Renderer->GetContext().GetWindowSize();
        PrepareSceneFramebuffer(size);
        RenderDepthPrepass(camera);
        if (m_Settings.AmbientOcclusion.Enabled)
        {
            const ProfilerSection section(profiler, "Ambient occlusion");
            m_AmbientOcclusion->Compute(*m_DepthPrepass, camera, m_Settings.AmbientOcclusion);
            m_Lights.AmbientOcclusion = {.Map = &m_AmbientOcclusion->GetResult(), .DirectLightingStrength = m_Settings.AmbientOcclusion.DirectLightingStrength};
        }

        m_BatchGroups.assign(m_SceneBatches.size(), NoGroup);
        if (m_Settings.OcclusionCulling)
        {
            const ProfilerSection section(profiler, "Occlusion culling");
            CullOccludedBatches(camera);
        }

        {
            const ProfilerSection section(profiler, "Scene");
            m_SceneFramebuffer->ClearColor(0, glm::vec4(SrgbToLinear(m_Settings.Background), 1.0f));
            m_Renderer->BeginScene(camera, m_SceneFramebuffer.get(), m_Lights);
            for (std::size_t index = 0; index < m_SceneBatches.size(); ++index)
            {
                const Batch& batch = m_SceneBatches[index];
                Pipeline* shading = GetShadingPipeline(*batch.Material->GetSpecification().Pipeline);
                Pipeline& pipeline = shading != nullptr ? *shading : *batch.Material->GetSpecification().Pipeline;
                if (m_BatchGroups[index] != NoGroup)
                {
                    m_Renderer->Submit(*batch.Mesh, pipeline, *batch.Material, m_OcclusionCulling->GetInstances(m_BatchGroups[index]));
                }
                else
                {
                    m_Renderer->Submit(*batch.Mesh, pipeline, *batch.Material, batch.First, batch.Count);
                }
            }
            m_Renderer->EndScene();
        }
        if (m_Lights.Environment.Map != nullptr)
        {
            RenderSky(camera, m_Lights.Environment, *m_SceneFramebuffer);
        }

        StorageBuffer* exposure = nullptr;
        if (m_Settings.AutoExposure.Enabled)
        {
            const ProfilerSection exposureSection(profiler, "Auto exposure");
            const auto now = std::chrono::steady_clock::now();
            if (!m_LastExposure)
            {
                m_AutoExposure->Reset();
            }
            const float elapsed = m_LastExposure ? std::chrono::duration<float>(now - *m_LastExposure).count() : 0.0f;
            m_AutoExposure->Update(*m_SceneFramebuffer, m_Settings.AutoExposure, std::min(elapsed, MaxExposureStep));
            m_LastExposure = now;
            exposure = &m_AutoExposure->GetExposure();
        }
        else
        {
            m_LastExposure.reset();
        }

        const ProfilerSection section(profiler, "Post-processing");
        m_PostProcessing->Apply(*m_SceneFramebuffer, target, camera, m_Settings.Exposure, m_Settings.Tonemap, exposure);
    }

    void SceneRenderer::PrepareSceneFramebuffer(glm::uvec2 size)
    {
        const std::uint32_t samples = std::clamp(m_Settings.Samples, 1U, m_Renderer->GetContext().GetMaxSamples());
        if (m_SceneFramebuffer->GetSpecification().Samples != samples)
        {
            FramebufferSpecification specification = m_SceneFramebuffer->GetSpecification();
            specification.Samples = samples;
            if (Scope<Framebuffer> framebuffer = m_Renderer->GetContext().CreateFramebuffer(specification); framebuffer != nullptr)
            {
                m_SceneFramebuffer = std::move(framebuffer);
            }
            else
            {
                m_Settings.Samples = m_SceneFramebuffer->GetSpecification().Samples;
            }
        }
        m_SceneFramebuffer->Resize(size.x, size.y);
        m_DepthPrepass->Resize(size.x, size.y);
    }

    void SceneRenderer::RenderDepthPrepass(const Camera& camera)
    {
        const ProfilerSection section(&m_Renderer->GetContext().GetProfiler(), "Depth prepass");
        m_SceneFramebuffer->ClearDepthStencil();
        m_Renderer->BeginScene(camera, m_SceneFramebuffer.get(), SceneLights{.Directional = std::nullopt});
        for (const Batch& batch : m_PrepassBatches)
        {
            if (batch.Material != nullptr)
            {
                m_Renderer->Submit(*batch.Mesh, *batch.Depth, *batch.Material, batch.First, batch.Count);
            }
            else
            {
                m_Renderer->Submit(*batch.Mesh, *batch.Depth, batch.First, batch.Count);
            }
        }
        m_Renderer->EndScene();
        m_SceneFramebuffer->CopyDepth(*m_DepthPrepass);
    }

    Pipeline* SceneRenderer::GetPrepassDepth(const Material& material) const
    {
        const PipelineSpecification& pipeline = material.GetSpecification().Pipeline->GetSpecification();
        if (!IsPrepassed(pipeline))
        {
            return nullptr;
        }
        if (Pipeline* cutout = GetCutoutDepth(material, pipeline.Culling); cutout != nullptr)
        {
            return cutout;
        }
        return m_DepthPipelines.at(static_cast<std::size_t>(pipeline.Culling)).get();
    }

    void SceneRenderer::CullOccludedBatches(const Camera& camera)
    {
        m_OcclusionCulling->BuildPyramid(*m_DepthPrepass);
        m_OcclusionGroups.clear();
        for (std::size_t index = 0; index < m_SceneBatches.size(); ++index)
        {
            const Batch& batch = m_SceneBatches[index];
            const PipelineSpecification& pipeline = batch.Material->GetSpecification().Pipeline->GetSpecification();
            if (pipeline.DepthTest && (pipeline.Compare == DepthCompare::Less || pipeline.Compare == DepthCompare::LessOrEqual))
            {
                m_BatchGroups[index] = static_cast<std::uint32_t>(m_OcclusionGroups.size());
                m_OcclusionGroups.push_back({.Mesh = batch.Mesh, .First = batch.First, .Count = batch.Count});
            }
        }
        m_OcclusionCulling->Cull(*m_Renderer, camera.GetViewProjection(), m_OcclusionGroups);
    }

    Pipeline* SceneRenderer::GetShadingPipeline(const Pipeline& pipeline)
    {
        if (!IsPrepassed(pipeline.GetSpecification()))
        {
            return nullptr;
        }
        PipelineSpecification specification = pipeline.GetSpecification();
        specification.Compare = DepthCompare::LessOrEqual;
        specification.DepthWrite = false;
        const auto found =
            std::ranges::find_if(m_ShadingPipelines, [&specification](const Scope<Pipeline>& shading) { return shading->GetSpecification() == specification; });
        if (found != m_ShadingPipelines.end())
        {
            return found->get();
        }
        Scope<Pipeline> shading = m_Renderer->GetContext().CreatePipeline(specification);
        if (shading == nullptr)
        {
            return nullptr;
        }
        return m_ShadingPipelines.emplace_back(std::move(shading)).get();
    }

    DirectionalShadow SceneRenderer::RenderShadows(const ShadowCamera& shadow)
    {
        const ProfilerSection section(&m_Renderer->GetContext().GetProfiler(), "Shadows");
        m_ShadowMap->Resize(shadow.Resolution, shadow.Resolution);

        m_ShadowMap->ClearDepthStencil();
        m_Renderer->BeginScene(shadow.View, m_ShadowMap.get(), SceneLights{.Directional = std::nullopt});
        for (const Batch& batch : m_ShadowBatches)
        {
            if (batch.Material != nullptr)
            {
                m_Renderer->Submit(*batch.Mesh, *GetCutoutDepth(*batch.Material, CullMode::None), *batch.Material, batch.First, batch.Count);
            }
            else
            {
                m_Renderer->Submit(*batch.Mesh, *m_ShadowPipeline, batch.First, batch.Count);
            }
        }
        m_Renderer->EndScene();

        m_ShadowViewProjection = shadow.View.GetViewProjection();
        return {.Map = m_ShadowMap.get(),
                .ViewProjection = m_ShadowViewProjection,
                .DepthBias = m_Settings.Shadows.DepthBias,
                .NormalBias = m_Settings.Shadows.NormalBias * shadow.TexelSize};
    }

    void SceneRenderer::Render(Scene& scene, Framebuffer* target)
    {
        const Entity entity = scene.FindPrimaryCamera();
        if (!entity.IsValid())
        {
            if (!m_ReportedNoCamera)
            {
                QUASAR_ENGINE_ERROR("Cannot draw a scene without a primary camera");
                m_ReportedNoCamera = true;
            }
            return;
        }
        m_ReportedNoCamera = false;

        Camera camera = entity.Get<CameraComponent>().Camera;
        const TransformComponent world = entity.GetWorldTransform();
        camera.SetPosition(world.Position);
        camera.SetOrientation(world.Rotation);
        Render(scene, camera, target);
    }
}
