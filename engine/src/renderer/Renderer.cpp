#include <quasar/renderer/Renderer.h>

#include <renderer/lighting/FogVolume.h>
#include <renderer/lighting/LightClusters.h>
#include <renderer/lighting/LightsBuffer.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/ShaderBindings.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>
#include <quasar/renderer/lighting/ReflectionProbes.h>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace Quasar
{
    namespace
    {
        struct CameraData
        {
            glm::mat4 ViewProjection{1.0f};
            glm::mat4 View{1.0f};
            glm::mat4 Projection{1.0f};
            glm::vec4 Position{0.0f};
        };

        struct ObjectData
        {
            glm::mat4 Model{1.0f};
            std::array<glm::vec4, 3> NormalMatrix{};
        };
        static_assert(sizeof(ObjectData) == 112, "The elements of the Objects block follow std430");

        struct ReflectionProbeData
        {
            glm::vec4 BoxMin{0.0f};
            glm::vec4 BoxMax{0.0f};
            glm::vec4 Position{0.0f};
        };

        struct LightProbesData
        {
            glm::vec4 IrradianceMin{0.0f};
            glm::vec4 IrradianceMax{0.0f};
            glm::vec4 IrradianceResolution{0.0f};
            glm::vec4 Reflections{0.0f};
            std::array<ReflectionProbeData, ReflectionProbes::MaxProbes> Probes{};
        };
        static_assert(sizeof(LightProbesData) == 448, "The LightProbes block follows std140");

        LightProbesData ToLightProbesData(const SceneLightProbes& probes)
        {
            LightProbesData data;
            if (probes.Irradiance != nullptr && probes.Irradiance->IsBaked())
            {
                const IrradianceVolume& volume = *probes.Irradiance;
                const glm::vec3 cell = volume.GetCellSize();
                data.IrradianceMin = glm::vec4(volume.GetBounds().Min, 1.0f);
                data.IrradianceMax = glm::vec4(volume.GetBounds().Max, 0.5f * std::min({cell.x, cell.y, cell.z}));
                data.IrradianceResolution = glm::vec4(glm::vec3(volume.GetResolution()), 0.0f);
            }
            if (probes.Reflections != nullptr)
            {
                const std::span<const ReflectionProbe> reflections = probes.Reflections->GetProbes();
                data.Reflections = {static_cast<float>(reflections.size()), static_cast<float>(probes.Reflections->GetRoughLevel()), 0.0f, 0.0f};
                for (std::size_t index = 0; index < reflections.size(); ++index)
                {
                    const ReflectionProbe& probe = reflections[index];
                    data.Probes.at(index) = {.BoxMin = glm::vec4(probe.Box.Min, std::max(probe.BlendDistance, 1e-4f)),
                                             .BoxMax = glm::vec4(probe.Box.Max, std::max(probe.Intensity, 0.0f)),
                                             .Position = glm::vec4(probe.Position, static_cast<float>(index))};
                }
            }
            return data;
        }

        ObjectData ToObjectData(const glm::mat4& transform)
        {
            const glm::mat3 normal = glm::inverseTranspose(glm::mat3(transform));
            return {.Model = transform, .NormalMatrix = {glm::vec4(normal[0], 0.0f), glm::vec4(normal[1], 0.0f), glm::vec4(normal[2], 0.0f)}};
        }

        Scope<Texture2D> CreateReflectionLookup(GraphicsContext& context)
        {
            constexpr std::uint32_t size = 128;
            constexpr std::uint32_t groupSize = 8;
            const Scope<Shader> shader = LoadEngineShader(context, "EnvironmentBRDF");
            Scope<Texture2D> lookup = context.CreateTexture2D({.Width = size,
                                                               .Height = size,
                                                               .Format = TextureFormat::Rgba16F,
                                                               .Filter = TextureFilter::Linear,
                                                               .Wrap = TextureWrap::ClampToEdge,
                                                               .Mipmaps = false},
                                                              {});
            if (shader == nullptr || lookup == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot create the reflection lookup of a renderer");
                return nullptr;
            }
            lookup->BindImage(0, 0);
            context.DispatchCompute(*shader, glm::uvec3(size / groupSize, size / groupSize, 1));
            return lookup;
        }
    }

    Renderer::Renderer(GraphicsContext& context, Scope<FrameUniformBuffer> camera, Scope<FrameStorageBuffer> objects, Scope<LightsBuffer> lights,
                       Scope<FrameUniformBuffer> probes, Scope<LightClusters> clusters, Scope<FogVolume> fog, Scope<Texture2D> reflectionLookup)
        : m_Context(&context), m_CameraBuffer(std::move(camera)), m_ObjectBuffer(std::move(objects)), m_LightsBuffer(std::move(lights)),
          m_ProbesBuffer(std::move(probes)), m_LightClusters(std::move(clusters)), m_FogVolume(std::move(fog)), m_ReflectionLookup(std::move(reflectionLookup))
    {
    }

    Renderer::~Renderer() = default;

    Scope<Renderer> Renderer::Create(GraphicsContext& context)
    {
        Scope<FrameUniformBuffer> camera = context.CreateFrameUniformBuffer(sizeof(CameraData), ShaderBindings::Camera);
        Scope<FrameStorageBuffer> objects = context.CreateFrameStorageBuffer(sizeof(ObjectData), ShaderBindings::Objects);
        Scope<LightsBuffer> lights = LightsBuffer::Create(context);
        Scope<FrameUniformBuffer> probes = context.CreateFrameUniformBuffer(sizeof(LightProbesData), ShaderBindings::LightProbes);
        Scope<LightClusters> clusters = LightClusters::Create(context);
        Scope<FogVolume> fog = FogVolume::Create(context);
        Scope<Texture2D> reflectionLookup = CreateReflectionLookup(context);
        if (camera == nullptr || objects == nullptr || lights == nullptr || probes == nullptr || clusters == nullptr || fog == nullptr ||
            reflectionLookup == nullptr)
        {
            return nullptr;
        }
        return Scope<Renderer>(new Renderer(context, std::move(camera), std::move(objects), std::move(lights), std::move(probes), std::move(clusters),
                                            std::move(fog), std::move(reflectionLookup)));
    }

    void Renderer::BeginScene(const Camera& camera, Framebuffer* target, const SceneLights& lights)
    {
        if (m_InScene)
        {
            QUASAR_ENGINE_ERROR("Cannot begin a scene before the previous one ends");
            return;
        }

        m_InScene = true;
        m_Target = target;
        const std::optional<std::uint32_t> cameraPart = m_CameraBuffer->Add(CameraData{.ViewProjection = camera.GetViewProjection(),
                                                                                       .View = camera.GetView(),
                                                                                       .Projection = camera.GetProjection(),
                                                                                       .Position = glm::vec4(camera.GetPosition(), 1.0f)});
        if (cameraPart)
        {
            m_CameraBuffer->Bind(*cameraPart);
        }
        m_LightsBuffer->Bind(lights);
        if (const std::optional<std::uint32_t> probesPart = m_ProbesBuffer->Add(ToLightProbesData(lights.Probes)))
        {
            m_ProbesBuffer->Bind(*probesPart);
        }
        if (lights.Probes.Irradiance != nullptr && lights.Probes.Irradiance->IsBaked())
        {
            lights.Probes.Irradiance->GetMap().Bind(ShaderBindings::IrradianceMap);
        }
        if (lights.Probes.Reflections != nullptr)
        {
            lights.Probes.Reflections->GetMap().Bind(ShaderBindings::ReflectionProbeMap);
        }
        const glm::uvec2 targetSize =
            m_Target != nullptr ? glm::uvec2(m_Target->GetSpecification().Width, m_Target->GetSpecification().Height) : m_Context->GetWindowSize();
        m_LightClusters->Bind(lights, camera, targetSize);
        m_BoundPipeline = nullptr;
        m_BoundMaterial = nullptr;
        if (lights.Shadow.Map != nullptr)
        {
            lights.Shadow.Map->BindDepthTexture(ShaderBindings::ShadowMap);
        }
        if (lights.AmbientOcclusion.Map != nullptr)
        {
            lights.AmbientOcclusion.Map->BindColorTexture(0, ShaderBindings::AmbientOcclusionMap);
        }
        if (lights.Environment.Map != nullptr)
        {
            lights.Environment.Map->GetReflections().Bind(ShaderBindings::ReflectionMap);
        }
        m_ReflectionLookup->Bind(ShaderBindings::ReflectionLookup);
        m_FogVolume->Bind(lights, camera);
        if (m_Target != nullptr)
        {
            m_Target->Bind();
        }
        else
        {
            m_Context->BindWindow();
        }
    }

    std::optional<PlacedObject> Renderer::PlaceObject(const glm::mat4& transform)
    {
        const std::optional<std::uint32_t> index = m_ObjectBuffer->Add(ToObjectData(transform));
        if (!index)
        {
            return std::nullopt;
        }
        return PlacedObject{.Index = *index, .Frame = m_Context->GetFrameNumber()};
    }

    void Renderer::Submit(const Mesh& mesh, Material& material, PlacedObject first, std::uint32_t count)
    {
        if (!CanDraw(first, count))
        {
            return;
        }
        BindPipeline(*material.GetSpecification().Pipeline);
        BindMaterial(material);
        Draw(mesh, first, count);
    }

    void Renderer::Submit(const Mesh& mesh, Pipeline& pipeline, Material& material, PlacedObject first, std::uint32_t count)
    {
        if (!CanDraw(first, count))
        {
            return;
        }
        BindPipeline(pipeline);
        BindMaterial(material);
        Draw(mesh, first, count);
    }

    void Renderer::BindObjects()
    {
        m_ObjectBuffer->Bind();
    }

    void Renderer::Submit(const Mesh& mesh, Pipeline& pipeline, Material& material, const IndirectInstances& instances)
    {
        if (instances.Objects == nullptr || instances.Commands == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot draw instances without their objects and their commands");
            return;
        }
        if (!CanDraw(instances.First, instances.Count))
        {
            return;
        }
        BindPipeline(pipeline);
        BindMaterial(material);
        instances.Objects->BindTo(ShaderBindings::Objects);
        m_Context->DrawInstancesIndirect(mesh.GetVertexArray(), *instances.Commands, instances.Command, instances.Count);
    }

    void Renderer::Submit(const Mesh& mesh, Material& material, const glm::mat4& transform)
    {
        if (const std::optional<PlacedObject> object = PlaceObject(transform))
        {
            Submit(mesh, material, *object);
        }
    }

    void Renderer::Submit(const Mesh& mesh, Pipeline& pipeline, PlacedObject first, std::uint32_t count)
    {
        if (!CanDraw(first, count))
        {
            return;
        }
        BindPipeline(pipeline);
        Draw(mesh, first, count);
    }

    void Renderer::Submit(const Mesh& mesh, Pipeline& pipeline, const glm::mat4& transform)
    {
        if (const std::optional<PlacedObject> object = PlaceObject(transform))
        {
            Submit(mesh, pipeline, *object);
        }
    }

    bool Renderer::CanDraw(PlacedObject first, std::uint32_t count) const
    {
        if (!m_InScene)
        {
            QUASAR_ENGINE_ERROR("Cannot draw a mesh outside of a scene");
            return false;
        }
        if (first.Frame != m_Context->GetFrameNumber())
        {
            QUASAR_ENGINE_ERROR("Cannot draw a mesh placed in another frame");
            return false;
        }
        if (std::uint64_t{first.Index} + count > m_ObjectBuffer->GetCount())
        {
            QUASAR_ENGINE_ERROR("Cannot draw {} instances from the object {}: the current frame placed {} objects", count, first.Index,
                                m_ObjectBuffer->GetCount());
            return false;
        }
        return true;
    }

    void Renderer::BindPipeline(Pipeline& pipeline)
    {
        if (&pipeline != m_BoundPipeline)
        {
            pipeline.Bind();
            m_BoundPipeline = &pipeline;
        }
    }

    void Renderer::BindMaterial(Material& material)
    {
        if (&material != m_BoundMaterial || material.HasChanged())
        {
            material.BindResources();
            m_BoundMaterial = &material;
        }
    }

    void Renderer::Draw(const Mesh& mesh, PlacedObject first, std::uint32_t count)
    {
        m_ObjectBuffer->Bind();
        m_Context->DrawInstances(mesh.GetVertexArray(), count, first.Index);
    }

    void Renderer::EndScene()
    {
        if (!m_InScene)
        {
            QUASAR_ENGINE_ERROR("Cannot end a scene that did not begin");
            return;
        }

        if (m_Target != nullptr)
        {
            m_Target->Unbind();
            m_Context->BindWindow();
        }
        m_Target = nullptr;
        m_InScene = false;
    }
}
