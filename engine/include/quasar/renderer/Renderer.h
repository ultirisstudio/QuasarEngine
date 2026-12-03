#pragma once

/// \file
/// \brief The renderer: draws meshes with their materials, seen from a camera and lit by the lights of a scene.
/// \author Kurogenshi
/// \date 2026-11-18

#include <quasar/core/Base.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/mesh/Mesh.h>

#include <glm/mat4x4.hpp>

#include <cstdint>
#include <optional>

namespace Quasar
{
    class FogVolume;
    class LightClusters;
    class LightsBuffer;

    /// @brief An object placed in the world for the current frame by Renderer::PlaceObject(), which the submissions of
    /// all the scenes of the frame can share.
    struct PlacedObject
    {
        std::uint32_t Index = 0; ///< The index of the object in the `u_Objects` array of the `Objects` storage block.
        std::uint64_t Frame = 0; ///< The GraphicsContext::GetFrameNumber() of the frame in which it was placed.
    };

    /// @brief Instances of a mesh that a compute shader chose to draw, for example the visible ones that
    /// OcclusionCulling keeps. See Renderer::Submit().
    struct IndirectInstances
    {
        /// The objects of the instances to draw, which the draw reads as the `Objects` storage block, from the index of
        /// First.
        StorageBuffer* Objects = nullptr;
        /// The commands, see GraphicsContext::DrawInstancesIndirect(). The command gives the number of instances to
        /// draw, and First as the first one.
        StorageBuffer* Commands = nullptr;
        std::uint32_t Command = 0; ///< The index of the command.
        PlacedObject First;        ///< The first of the instances that can be drawn, given by Renderer::PlaceObject().
        std::uint32_t Count = 0;   ///< The most instances that can be drawn, placed one after the other from First.
    };

    /// @brief Draws meshes with their materials, seen from a camera and lit by the lights of a scene, into a framebuffer
    /// or the window.
    ///
    /// The shaders read the camera and the lights from these uniform blocks, and the objects and the point and spot
    /// lights from these storage blocks. The materials use the uniform binding 1:
    /// ```glsl
    /// layout(std140, binding = 0) uniform Camera
    /// {
    ///     mat4 u_ViewProjection;
    ///     mat4 u_View;
    ///     mat4 u_Projection;
    ///     vec4 u_CameraPosition;
    /// };
    /// struct ObjectData
    /// {
    ///     mat4 Model;
    ///     mat3 NormalMatrix; // transpose(inverse(mat3(Model))), which turns the normals into world space.
    /// };
    /// layout(std430, binding = 2) readonly buffer Objects
    /// {
    ///     ObjectData u_Objects[];
    /// };
    /// layout(std140, binding = 3) uniform Lights
    /// {
    ///     vec3 u_DirectionalDirection; // The direction in which the light goes, with a length of 1.
    ///     vec3 u_DirectionalColor;     // The linear color multiplied by the intensity, black without a directional light.
    ///     mat4 u_ShadowViewProjection; // DirectionalShadow::ViewProjection.
    ///     vec4 u_Shadow;               // 1 with shadows, the depth bias, the normal bias and 1 / the size of the map.
    ///     vec4 u_AmbientOcclusion;     // 1 with ambient occlusion and the share applied to the direct lights.
    ///     mat4 u_WorldToEnvironment;   // SceneEnvironment::WorldToEnvironment.
    ///     vec4 u_Environment;          // 1 with an environment, Environment::GetRoughLevel() and the intensity.
    ///     vec4 u_EnvironmentDiffuse[9]; // SphericalHarmonics::GetDiffuseCoefficients() by the intensity, in rgb.
    ///     vec4 u_Fog;                  // HeightFog::Density, Falloff, Height and MaxOpacity, all 0 without a fog.
    ///     vec4 u_FogColor;             // The linear color of the fog, in rgb.
    ///     vec4 u_FogSun;               // The linear color of the fog by u_DirectionalColor and SunScattering, in rgb,
    ///                                  // and HeightFog::Anisotropy in w.
    /// };
    /// struct LocalLight
    /// {
    ///     vec4 PositionRange;  // The position in xyz and the range in w.
    ///     vec4 ColorInner;     // The linear color multiplied by the intensity in rgb, and the cosine of the inner angle in w.
    ///     vec4 DirectionOuter; // The axis, with a length of 1, in xyz and the cosine of the outer angle in w.
    /// };
    /// layout(std140, binding = 5) uniform LightGrid
    /// {
    ///     mat4 u_ClusterInverseProjection; // The inverse of the projection of the camera.
    ///     uvec4 u_ClusterCount;            // LightClusterCount, and MaxLightsPerCluster in w.
    ///     vec4 u_ClusterSlices;            // The scale and the bias of the log of the depth, and the size of a cluster in pixels.
    ///     vec4 u_ClusterDepth;             // The depth of the start of the first slice and of the end of the last one.
    ///     uvec4 u_LocalLightRange;         // The first light of the scene in u_LocalLights, and the number of its lights.
    /// };
    /// layout(std140, binding = 6) uniform FogVolume
    /// {
    ///     mat4 u_FogViewToWorld; // The inverse of the view of the camera.
    ///     vec4 u_FogVolume;      // 1 with a volume, the depth where it ends, and the scale and the bias of the log of the depth.
    ///     vec4 u_FogAlbedo;      // The linear color of the fog in rgb, and the depth where the volume starts in w.
    ///     mat4 u_FogPreviousViewProjection; // The view projection of the previous frame of the FogHistory.
    ///     vec4 u_FogPreviousDepth;          // The row of its view that gives minus the depth of a point.
    ///     vec4 u_FogHistory;     // 1 to blend with the history, the share of the new frame, and the previous scale and bias.
    ///     vec4 u_FogJitter;      // The offset of the point that each cell lights, in cells, from -0.5 to 0.5.
    /// };
    /// layout(std140, binding = 7) uniform LightProbes
    /// {
    ///     vec4 u_IrradianceMin;        // The minimum of the box of the IrradianceVolume, and 1 with a baked volume in w.
    ///     vec4 u_IrradianceMax;        // The maximum of the box, and half a cell in w, lit outside the box, then faded.
    ///     vec4 u_IrradianceResolution; // The number of probes along each axis.
    ///     vec4 u_ReflectionProbeCount; // The number of reflection probes, and ReflectionProbes::GetRoughLevel() in y.
    ///     ReflectionProbeData u_ReflectionProbes[8]; // The reflection probes by index.
    /// };
    /// struct ReflectionProbeData
    /// {
    ///     vec4 BoxMin;   // The minimum of ReflectionProbe::Box, and ReflectionProbe::BlendDistance in w.
    ///     vec4 BoxMax;   // The maximum of ReflectionProbe::Box, and ReflectionProbe::Intensity in w.
    ///     vec4 Position; // ReflectionProbe::Position, and the index of its cube in w.
    /// };
    /// layout(std430, binding = 3) readonly buffer LocalLights
    /// {
    ///     LocalLight u_LocalLights[];
    /// };
    /// layout(std430, binding = 4) readonly buffer LightClusters
    /// {
    ///     uint u_ClusterLights[]; // The number of lights of each cluster, then MaxLightsPerCluster lights per cluster.
    /// };
    /// ```
    /// The bindings are the ones of ShaderBindings, and the shadow map is read from the texture slot
    /// ShaderBindings::ShadowMap, with `layout(binding = 15) uniform sampler2DShadow u_ShadowMap;`. The ambient
    /// occlusion is read from the slot ShaderBindings::AmbientOcclusionMap, with
    /// `layout(binding = 14) uniform sampler2D u_AmbientOcclusionMap;`, at the pixel being drawn. Without an
    /// environment, `u_EnvironmentDiffuse[0]` holds the ambient of the directional light, so that it lights every
    /// direction evenly. The reflections of the environment are read from the slot ShaderBindings::ReflectionMap, with
    /// `layout(binding = 12) uniform samplerCube u_ReflectionMap;`. The slot ShaderBindings::ReflectionLookup always
    /// holds, with `layout(binding = 13) uniform sampler2D u_ReflectionLookup;`, the share of the light that a GGX
    /// surface reflects, for the cosine between its normal and the view in x and its perceptual roughness in y: red
    /// multiplied by the reflectance plus green.
    ///
    /// With a baked SceneLightProbes::Irradiance, its probes are read from the slot ShaderBindings::IrradianceMap, with
    /// `layout(binding = 9) uniform sampler3D u_IrradianceMap;`, see IrradianceVolume::GetMap(). The function
    /// `GetAmbientDiffuse()` of `include/Lights.glsl` gives the diffuse light at a point, from the probes inside the
    /// volume and from the environment outside of it. With SceneLightProbes::Reflections, the reflection probes are read
    /// from the slot ShaderBindings::ReflectionProbeMap, with `layout(binding = 10) uniform samplerCubeArray
    /// u_ReflectionProbeMap;`, and `GetAmbientReflection()` gives the reflected light at a point, from the probes whose
    /// box holds it and then from the environment. Inside a volume, the environment that no probe covers is reflected
    /// with the share of its diffuse light that the volume keeps, given by `GetEnvironmentVisibility()`, so that the
    /// sky does not shine in the reflections of a closed room.
    ///
    /// The point and spot lights are sorted into clusters, as in clustered forward shading: the view is cut into
    /// LightClusterCount boxes, in tiles across the image and in slices of depth that grow with the distance. At each
    /// BeginScene() with point or spot lights, a compute shader of the engine resources lists the lights whose range
    /// reaches each cluster, so a pixel only goes through the lights of its cluster and a scene can have as many lights
    /// as it needs. A point light is a LocalLight whose cone covers every direction. The engine shaders find the cluster
    /// of a pixel and loop over its lights with the functions of `include/Lights.glsl`. A cluster keeps at most
    /// MaxLightsPerCluster lights.
    ///
    /// The fog hides each pixel by the fog between the camera and its position in the world, with the functions
    /// `ApplyFog()` and `ApplySkyFog()` of `include/Fog.glsl`, which the engine shaders include after
    /// `include/Common.glsl` and `include/Lights.glsl`. When HeightFog::VolumeDistance is above 0, BeginScene() runs two
    /// compute shaders, after the clusters: the first lights each of the FogVolumeSize cells of the view, through the
    /// shadow map and with the point and spot lights of its cluster, and the second adds them up from the camera. The
    /// result is read from the slot ShaderBindings::FogVolumeMap, with `layout(binding = 11) uniform sampler3D
    /// u_FogVolumeMap;`: the light that the fog scatters toward the camera in rgb, and the share of the light that goes
    /// through in alpha, at the end of each slice of depth. The slices grow with the depth as the ones of the clusters.
    /// With a SceneLights::FogHistory, the first compute shader blends each cell with the cell of the previous frame
    /// at the same place in the world. It is a section "Fog volume" of the profiler.
    ///
    /// The vertex shaders read the object of each instance with `u_Objects[gl_BaseInstanceARB + gl_InstanceID]`, after
    /// `#extension GL_ARB_shader_draw_parameters : require` on the line after `#version`.
    ///
    /// A scene is drawn between BeginScene() and EndScene(), and each Submit() draws one mesh, or several instances of
    /// it, at once. The target is not cleared, so that several scenes can be drawn into it. BeginScene() binds the
    /// blocks of the renderer, and each Submit() binds a pipeline, or the values and the textures of a material, only
    /// when they differ from the previous draw of the scene. So between BeginScene() and EndScene(), the pipelines and
    /// the materials submitted must stay alive, and nothing else should bind pipelines, blocks or textures.
    ///
    /// The shaders compute and write linear colors, which can go above 1, for example into a framebuffer of format
    /// FramebufferFormat::Rgba16F. The SceneRenderer turns them into the colors of the screen at the end.
    class Renderer
    {
    public:
        /// @brief Creates a renderer that draws with a context.
        /// @return The renderer, or nullptr if the context cannot create its uniform buffers. The reason is logged as
        /// an engine error.
        static Scope<Renderer> Create(GraphicsContext& context);

        ~Renderer();

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;
        Renderer(Renderer&&) = delete;
        Renderer& operator=(Renderer&&) = delete;

        /// @brief Starts a scene seen from a camera.
        /// @param camera The camera, whose viewport size should be the size of the target.
        /// @param target The framebuffer to draw into, or nullptr for the window. It must stay alive until EndScene().
        /// @param lights The lights of the scene.
        ///
        /// A scene started before the previous one ended is refused with an engine error.
        void BeginScene(const Camera& camera, Framebuffer* target = nullptr, const SceneLights& lights = {});

        /// @brief Computes the object block of a mesh placed in the world, once for all the scenes of the current
        /// frame, for example the shadows, the depth prepass and the scene itself. It can be called outside of a scene.
        /// @param transform The matrix that places the mesh in the world.
        /// @return The placed object, which Submit() accepts until GraphicsContext::EndFrame(), or nullopt if its block
        /// cannot be written. The reason is logged as an engine error.
        std::optional<PlacedObject> PlaceObject(const glm::mat4& transform);

        /// @brief Makes the next dispatches read the objects placed in the current frame from the `Objects` storage
        /// block, for example to test which ones are visible. It can be called outside of a scene.
        void BindObjects();

        /// @brief Draws instances of a mesh with a material, in one draw.
        /// @param mesh The mesh.
        /// @param material The material.
        /// @param first The place of the first instance, given by PlaceObject() in the current frame.
        /// @param count The number of instances, whose objects were placed one after the other from first.
        ///
        /// A mesh submitted outside of a scene, placed in another frame or with more instances than the frame placed
        /// objects from first, is not drawn and logs an engine error.
        void Submit(const Mesh& mesh, Material& material, PlacedObject first, std::uint32_t count = 1);

        /// @brief Places a mesh with PlaceObject() and draws it with a material.
        void Submit(const Mesh& mesh, Material& material, const glm::mat4& transform);

        /// @brief Draws instances of a mesh with a pipeline and no material, in one draw, for example to draw only the
        /// depth of the scene.
        /// @param mesh The mesh.
        /// @param pipeline The pipeline, whose shader reads only the blocks of the renderer.
        /// @param first The place of the first instance, given by PlaceObject() in the current frame.
        /// @param count The number of instances, whose objects were placed one after the other from first.
        ///
        /// A mesh refused as with the other Submit() is not drawn and logs an engine error.
        void Submit(const Mesh& mesh, Pipeline& pipeline, PlacedObject first, std::uint32_t count = 1);

        /// @brief Places a mesh with PlaceObject() and draws it with a pipeline and no material.
        void Submit(const Mesh& mesh, Pipeline& pipeline, const glm::mat4& transform);

        /// @brief Draws instances of a mesh with a pipeline and the values and the textures of a material, in one draw,
        /// for example to draw only the depth of a material with another shader. See
        /// PipelineLibrary::GetCutoutDepth().
        /// @param mesh The mesh.
        /// @param pipeline The pipeline, whose shader reads the block and the textures of the material.
        /// @param material The material, whose pipeline is not bound.
        /// @param first The place of the first instance, given by PlaceObject() in the current frame.
        /// @param count The number of instances, whose objects were placed one after the other from first.
        ///
        /// A mesh refused as with the other Submit() is not drawn and logs an engine error.
        void Submit(const Mesh& mesh, Pipeline& pipeline, Material& material, PlacedObject first, std::uint32_t count = 1);

        /// @brief Draws the instances of a mesh that a compute shader chose, with a pipeline and the values and the
        /// textures of a material, in one draw. See GraphicsContext::DrawInstancesIndirect().
        /// @param mesh The mesh.
        /// @param pipeline The pipeline, whose shader reads the block and the textures of the material.
        /// @param material The material, whose pipeline is not bound.
        /// @param instances The instances. Instances without objects or commands are not drawn and log an engine error,
        /// and so are instances refused as with the other Submit().
        void Submit(const Mesh& mesh, Pipeline& pipeline, Material& material, const IndirectInstances& instances);

        /// @brief Ends the scene, and makes the next draws go into the window. Ending without a scene is refused with
        /// an engine error.
        void EndScene();

        /// @brief Returns the context that the renderer draws with.
        GraphicsContext& GetContext() const { return *m_Context; }

    private:
        Renderer(GraphicsContext& context, Scope<FrameUniformBuffer> camera, Scope<FrameStorageBuffer> objects, Scope<LightsBuffer> lights,
                 Scope<FrameUniformBuffer> probes, Scope<LightClusters> clusters, Scope<FogVolume> fog, Scope<Texture2D> reflectionLookup);

        bool CanDraw(PlacedObject first, std::uint32_t count) const;
        void BindPipeline(Pipeline& pipeline);
        void BindMaterial(Material& material);
        void Draw(const Mesh& mesh, PlacedObject first, std::uint32_t count);

        GraphicsContext* m_Context;
        Scope<FrameUniformBuffer> m_CameraBuffer;
        Scope<FrameStorageBuffer> m_ObjectBuffer;
        Scope<LightsBuffer> m_LightsBuffer;
        Scope<FrameUniformBuffer> m_ProbesBuffer;
        Scope<LightClusters> m_LightClusters;
        Scope<FogVolume> m_FogVolume;
        Scope<Texture2D> m_ReflectionLookup;
        Framebuffer* m_Target = nullptr;
        const Pipeline* m_BoundPipeline = nullptr;
        const Material* m_BoundMaterial = nullptr;
        bool m_InScene = false;
    };
}
