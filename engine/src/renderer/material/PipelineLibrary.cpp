#include <quasar/renderer/material/PipelineLibrary.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace Quasar
{
    namespace
    {
        PipelineDefinition GetUnlitDefinition(ShaderSpecification shader)
        {
            return {.Shader = std::move(shader),
                    .Uniforms = {{"Color", UniformType::Vec4}},
                    .Textures = {{.Name = "Texture", .Slot = 0}},
                    .SetDefaults = [](Material& material) { material.SetVec4("Color", glm::vec4(1.0f)); }};
        }

        PipelineDefinition GetBlinnPhongDefinition(ShaderSpecification shader)
        {
            return {.Shader = std::move(shader),
                    .Uniforms = {{"Color", UniformType::Vec4}, {"Specular", UniformType::Float}, {"Shininess", UniformType::Float}},
                    .Textures = {{.Name = "Texture", .Slot = 0}},
                    .SetDefaults = [](Material& material)
                    {
                        material.SetVec4("Color", glm::vec4(1.0f));
                        material.SetFloat("Specular", 0.5f);
                        material.SetFloat("Shininess", 32.0f);
                    }};
        }

        PipelineDefinition GetPbrDefinition(ShaderSpecification shader)
        {
            return {.Shader = std::move(shader),
                    .Uniforms = {{"Color", UniformType::Vec4},
                                 {"Emissive", UniformType::Vec3},
                                 {"EmissiveIntensity", UniformType::Float},
                                 {"Metallic", UniformType::Float},
                                 {"Roughness", UniformType::Float},
                                 {"NormalScale", UniformType::Float},
                                 {"OcclusionStrength", UniformType::Float},
                                 {"Tiling", UniformType::Vec2},
                                 {"TilingOffset", UniformType::Vec2},
                                 {"AlphaCutoff", UniformType::Float}},
                    .Textures = {{.Name = "Texture", .Slot = 0},
                                 {.Name = "NormalMap", .Slot = 1, .Default = DefaultTexture::FlatNormal},
                                 {.Name = "MetallicRoughnessMap", .Slot = 2},
                                 {.Name = "OcclusionMap", .Slot = 3},
                                 {.Name = "EmissiveMap", .Slot = 4}},
                    .SetDefaults = [](Material& material)
                    {
                        material.SetVec4("Color", glm::vec4(1.0f));
                        material.SetVec3("Emissive", glm::vec3(0.0f));
                        material.SetFloat("EmissiveIntensity", 1.0f);
                        material.SetFloat("Metallic", 0.0f);
                        material.SetFloat("Roughness", 0.5f);
                        material.SetFloat("NormalScale", 1.0f);
                        material.SetFloat("OcclusionStrength", 1.0f);
                        material.SetVec2("Tiling", glm::vec2(1.0f));
                        material.SetVec2("TilingOffset", glm::vec2(0.0f));
                        material.SetFloat("AlphaCutoff", 0.0f);
                    }};
        }
    }

    Pipeline* PipelineLibrary::Add(std::string name, PipelineDefinition definition)
    {
        if (name.empty())
        {
            QUASAR_ENGINE_ERROR("Cannot add a pipeline without a name");
            return nullptr;
        }
        if (Find(name) != nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot add the pipeline '{}': the library already has one of this name", name);
            return nullptr;
        }

        Scope<Quasar::Shader> shader = m_Context->CreateShader(definition.Shader);
        if (shader == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot add the pipeline '{}': its shader cannot be created", name);
            return nullptr;
        }
        definition.State.Shader = shader.get();
        Scope<Quasar::Pipeline> pipeline = m_Context->CreatePipeline(definition.State);
        if (pipeline == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot add the pipeline '{}': it cannot be created", name);
            return nullptr;
        }

        Entry entry{.Name = std::move(name), .Shader = std::move(shader), .Pipeline = std::move(pipeline)};
        if (definition.CutoutDepthShader && !AddCutoutDepth(entry, *definition.CutoutDepthShader))
        {
            return nullptr;
        }
        entry.Definition = std::move(definition);
        Pipeline* added = entry.Pipeline.get();
        m_Entries.push_back(std::move(entry));
        return added;
    }

    bool PipelineLibrary::AddCutoutDepth(Entry& entry, const ShaderSpecification& shader) const
    {
        entry.CutoutShader = m_Context->CreateShader(shader);
        if (entry.CutoutShader == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot add the pipeline '{}': the shader of its cut out depth cannot be created", entry.Name);
            return false;
        }
        for (const CullMode culling : {CullMode::None, CullMode::Back, CullMode::Front})
        {
            Scope<Quasar::Pipeline>& depth = entry.CutoutDepth.at(static_cast<std::size_t>(culling));
            depth = m_Context->CreatePipeline(
                {.Shader = entry.CutoutShader.get(), .Culling = culling, .AlphaToCoverage = entry.Pipeline->GetSpecification().AlphaToCoverage});
            if (depth == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot add the pipeline '{}': the pipelines of its cut out depth cannot be created", entry.Name);
                return false;
            }
        }
        return true;
    }

    bool PipelineLibrary::AddDefaults()
    {
        struct DefaultPipeline
        {
            std::string_view Name;
            std::string_view Shader;
            PipelineDefinition (*GetDefinition)(ShaderSpecification);
            CullMode Culling;
            const char* CutoutDepthShader = nullptr;
        };
        const std::array<DefaultPipeline, 4> defaults{
            {{.Name = Unlit, .Shader = Unlit, .GetDefinition = &GetUnlitDefinition, .Culling = CullMode::Back},
             {.Name = BlinnPhong, .Shader = BlinnPhong, .GetDefinition = &GetBlinnPhongDefinition, .Culling = CullMode::Back},
             {.Name = Pbr, .Shader = Pbr, .GetDefinition = &GetPbrDefinition, .Culling = CullMode::Back, .CutoutDepthShader = "PBRDepth"},
             {.Name = PbrDoubleSided, .Shader = Pbr, .GetDefinition = &GetPbrDefinition, .Culling = CullMode::None, .CutoutDepthShader = "PBRDepth"}}};

        bool added = true;
        for (const DefaultPipeline& pipeline : defaults)
        {
            std::optional<ShaderSpecification> shader = ReadEngineShader(pipeline.Shader);
            if (!shader)
            {
                added = false;
                continue;
            }
            PipelineDefinition definition = pipeline.GetDefinition(std::move(*shader));
            definition.State.Culling = pipeline.Culling;
            if (pipeline.CutoutDepthShader != nullptr)
            {
                definition.State.AlphaToCoverage = true;
                definition.CutoutDepthShader = ReadEngineShader(pipeline.CutoutDepthShader);
                if (!definition.CutoutDepthShader)
                {
                    added = false;
                    continue;
                }
            }
            added = Add(std::string(pipeline.Name), std::move(definition)) != nullptr && added;
        }
        return added;
    }

    Pipeline* PipelineLibrary::Get(std::string_view name) const
    {
        const Entry* entry = Find(name);
        return entry != nullptr ? entry->Pipeline.get() : nullptr;
    }

    Pipeline* PipelineLibrary::GetCutoutDepth(const Pipeline& pipeline, CullMode culling) const
    {
        const auto entry = std::ranges::find_if(m_Entries, [&pipeline](const Entry& candidate) { return candidate.Pipeline.get() == &pipeline; });
        return entry != m_Entries.end() ? entry->CutoutDepth.at(static_cast<std::size_t>(culling)).get() : nullptr;
    }

    Scope<Material> PipelineLibrary::CreateMaterial(std::string_view name) const
    {
        const Entry* entry = Find(name);
        if (entry == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create a material of the pipeline '{}': the library has none of this name", name);
            return nullptr;
        }

        Scope<Material> material = Material::Create(*m_Context, {.Pipeline = entry->Pipeline.get(),
                                                                 .UniformBinding = entry->Definition.UniformBinding,
                                                                 .Uniforms = entry->Definition.Uniforms,
                                                                 .Textures = entry->Definition.Textures});
        if (material != nullptr && entry->Definition.SetDefaults)
        {
            entry->Definition.SetDefaults(*material);
        }
        return material;
    }

    const PipelineLibrary::Entry* PipelineLibrary::Find(std::string_view name) const
    {
        const auto entry = std::ranges::find(m_Entries, name, &Entry::Name);
        return entry != m_Entries.end() ? &*entry : nullptr;
    }
}
