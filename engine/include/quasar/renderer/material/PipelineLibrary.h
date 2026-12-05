#pragma once

/// \file
/// \brief The pipelines that an application shares by name, with the description of their materials.
/// \author Kurogenshi
/// \date 2026-11-19

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/UniformBlockLayout.h>
#include <quasar/renderer/material/Material.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Quasar
{
    /// @brief Everything that a PipelineLibrary needs to add a pipeline and to create its materials.
    struct PipelineDefinition
    {
        ShaderSpecification Shader;              ///< The shader, which the library creates and owns.
        PipelineSpecification State{};           ///< The state of the draws. Its Shader is replaced by the one of the library.
        std::uint32_t UniformBinding = 1;        ///< The binding of the uniform block of the materials.
        UniformBlockLayout Uniforms{};           ///< The members of the uniform block of the materials.
        std::vector<MaterialTexture> Textures{}; ///< The textures of the materials.

        /// Gives its first values to each material that PipelineLibrary::CreateMaterial() creates. Without it, the
        /// values start at zero.
        std::function<void(Material&)> SetDefaults{};

        /// The shader that draws the depth of the materials, with the block and the textures of the material. The
        /// SceneRenderer draws with it the depth prepass of all the materials of the pipeline, and the shadows of the ones
        /// whose `AlphaCutoff` (float) is above 0, so that they leave out the pixels that the material does not draw. In
        /// the depth prepass, it writes the normal of the surface in the space of the camera in xyz, and its perceptual
        /// roughness in w, at `layout(location = 1)`, with its coverage in the alpha of `layout(location = 0)`. Without
        /// it, the depth of each mesh is drawn whole, with the normal of its vertices and a roughness of 1. See
        /// PipelineLibrary::GetDepth(). Its pipelines take the PipelineSpecification::AlphaToCoverage of State.
        std::optional<ShaderSpecification> DepthShader{};
    };

    /// @brief The pipelines that an application shares, each with a name and the description of its materials.
    ///
    /// The library owns its shaders and its pipelines, which stay at the same address until it is destroyed, so it
    /// must outlive the materials that use them. AddDefaults() adds the pipelines of the engine:
    /// - `Unlit`: the color of a texture multiplied by `Color` (vec4), without light.
    /// - `BlinnPhong`: the same color lit by the lights of the Renderer, with a highlight of strength `Specular` (float)
    ///   and of sharpness `Shininess` (float).
    /// - `PBR`: physically based shading with metals and roughness, described below.
    /// - `PBRDoubleSided`: the same materials, whose triangles are drawn from both sides, for example for leaves or
    ///   cloth. A side seen from behind is lit as the other side.
    ///
    /// Their materials read the texture `Texture` in the slot 0, and start white, with a `Specular` of 0.5 and a
    /// `Shininess` of 32. `Color` is in sRGB, as in a color picker, with a linear alpha. All write linear colors, see
    /// Renderer.
    ///
    /// The `PBR` materials follow the metallic and roughness model of glTF:
    /// - `Color` (vec4) and `Texture` (slot 0, TextureFormat::Srgba8): the base color, which is the diffuse color of a
    ///   nonmetal and the color of the reflections of a metal.
    /// - `Metallic` (float, 0 to 1) and `Roughness` (float, 0 for a mirror to 1 for a matte surface), multiplied by the
    ///   blue and the green channels of `MetallicRoughnessMap` (slot 2, TextureFormat::Rgba8).
    /// - `NormalMap` (slot 1, TextureFormat::Rgba8): the normals in the space of the tangents, with green toward the top
    ///   of the image as in OpenGL, tilted by `NormalScale` (float). The meshes need tangents, see Vertex::Tangent.
    ///   Where its mipmaps blend normals of different directions, the surface becomes rougher, as the bumps that the
    ///   pixel covers would make it, so that the far surfaces do not flicker.
    /// - `OcclusionMap` (slot 3, TextureFormat::Rgba8): how much ambient light reaches the surface, in red, applied by
    ///   `OcclusionStrength` (float, 0 to 1). It can be the same texture as `MetallicRoughnessMap`.
    /// - `Emissive` (vec3, in sRGB) multiplied by `EmissiveIntensity` (float) and by `EmissiveMap` (slot 4,
    ///   TextureFormat::Srgba8): the light that the surface gives, which can go above 1 for the bloom.
    /// - `Tiling` (vec2) and `TilingOffset` (vec2): all the textures are read at the texture coordinates of the mesh
    ///   multiplied by `Tiling`, then moved by `TilingOffset`, for example to repeat a texture on a large ground.
    /// - `AlphaCutoff` (float, 0 to 1): the pixels whose alpha, from `Color` and `Texture`, is below it are not drawn,
    ///   for example to cut leaves out of their squares. Their depth is drawn by `PBRDepth`, so that the SceneRenderer
    ///   leaves these pixels out of the shadows and of the ambient occlusion too. See GetDepth(). With several
    ///   samples per pixel, the pixels on the edge of the cut are partly covered, with PipelineSpecification::
    ///   AlphaToCoverage, so the edges stay smooth instead of jagged.
    ///
    /// They start white, not metallic, with a `Roughness` of 0.5, a `NormalScale`, an `OcclusionStrength`, an
    /// `EmissiveIntensity` and a `Tiling` of 1, a black `Emissive`, no `TilingOffset` and no `AlphaCutoff`. A light of
    /// intensity 1 makes a white matte surface that faces it white, as with `BlinnPhong`. The environment of the scene
    /// lights them from every direction, in the diffuse color and in the reflections, see SceneLights::Environment.
    class PipelineLibrary
    {
    public:
        static constexpr std::string_view Unlit = "Unlit";                   ///< The name of the pipeline without light.
        static constexpr std::string_view BlinnPhong = "BlinnPhong";         ///< The name of the Blinn-Phong pipeline.
        static constexpr std::string_view Pbr = "PBR";                       ///< The name of the physically based pipeline.
        static constexpr std::string_view PbrDoubleSided = "PBRDoubleSided"; ///< The name of the double-sided `PBR` pipeline.

        /// @brief Creates an empty library whose pipelines are created with a context, which must outlive it.
        explicit PipelineLibrary(GraphicsContext& context) : m_Context(&context) {}

        ~PipelineLibrary() = default;

        PipelineLibrary(const PipelineLibrary&) = delete;
        PipelineLibrary& operator=(const PipelineLibrary&) = delete;
        PipelineLibrary(PipelineLibrary&&) = delete;
        PipelineLibrary& operator=(PipelineLibrary&&) = delete;

        /// @brief Creates the shader and the pipeline of a definition, under a name.
        /// @return The pipeline, or nullptr if the name is empty or already used, or if the shader or the pipeline cannot
        /// be created. The reason is logged as an engine error.
        Pipeline* Add(std::string name, PipelineDefinition definition);

        /// @brief Adds the pipelines of the engine, from the shaders of the engine resources.
        /// @return True if all of them were added. The reason a pipeline is missing is logged as an engine error.
        bool AddDefaults();

        /// @brief Returns the pipeline of a name, or nullptr if the library has none.
        Pipeline* Get(std::string_view name) const;

        /// @brief Returns the pipeline that draws the depth of the materials of a pipeline of the library, with a culling,
        /// or nullptr if the library does not have the pipeline or if its definition has no PipelineDefinition::DepthShader.
        Pipeline* GetDepth(const Pipeline& pipeline, CullMode culling) const;

        /// @brief Creates a material of a pipeline, with the first values of its definition.
        /// @return The material, or nullptr if the library has no pipeline of this name or if the material cannot be
        /// created. The reason is logged as an engine error.
        [[nodiscard]] Scope<Material> CreateMaterial(std::string_view name) const;

    private:
        struct Entry
        {
            std::string Name;
            PipelineDefinition Definition{};
            Scope<Quasar::Shader> Shader;
            Scope<Quasar::Pipeline> Pipeline;
            Scope<Quasar::Shader> DepthShader{};
            std::array<Scope<Quasar::Pipeline>, 3> Depth{};
        };

        const Entry* Find(std::string_view name) const;
        bool AddDepth(Entry& entry, const ShaderSpecification& shader) const;

        GraphicsContext* m_Context;
        std::vector<Entry> m_Entries;
    };
}
