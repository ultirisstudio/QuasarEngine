#include <quasar/renderer/OcclusionCulling.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/EngineShaders.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Quasar
{
    namespace
    {
        struct GroupData
        {
            glm::vec4 Min{0.0f};
            glm::vec4 Max{0.0f};
            std::uint32_t First = 0;
            std::uint32_t Count = 0;
            std::uint32_t IndexCount = 0;
            std::uint32_t Tested = 0;
        };
        static_assert(sizeof(GroupData) == 48, "The elements of the Groups block follow std430");

        constexpr std::size_t CommandSize = 5 * sizeof(std::uint32_t);
        constexpr std::size_t ObjectSize = 112;
        constexpr std::uint32_t GroupsBinding = 0;
        constexpr std::uint32_t CommandsBinding = 1;
        constexpr std::uint32_t ObjectsBinding = 5;
        constexpr std::uint32_t PyramidGroupSize = 8;
        constexpr std::uint32_t MaxGroups = 65535;

        std::uint32_t DivideRoundingUp(std::uint32_t value, std::uint32_t divisor)
        {
            return (value + divisor - 1) / divisor;
        }
    }

    OcclusionCulling::OcclusionCulling(GraphicsContext& context, Scope<Shader> pyramidShader, Scope<Shader> cullingShader, Scope<FrameStorageBuffer> groups)
        : m_Context(&context), m_PyramidShader(std::move(pyramidShader)), m_CullingShader(std::move(cullingShader)), m_Groups(std::move(groups))
    {
    }

    Scope<OcclusionCulling> OcclusionCulling::Create(GraphicsContext& context)
    {
        Scope<Shader> pyramidShader = LoadEngineShader(context, "DepthPyramid");
        Scope<Shader> cullingShader = LoadEngineShader(context, "OcclusionCulling");
        Scope<FrameStorageBuffer> groups = context.CreateFrameStorageBuffer(sizeof(GroupData), GroupsBinding);
        if (pyramidShader == nullptr || cullingShader == nullptr || groups == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create an occlusion culling");
            return nullptr;
        }
        Scope<OcclusionCulling> culling(new OcclusionCulling(context, std::move(pyramidShader), std::move(cullingShader), std::move(groups)));
        if (!culling->Reserve(1, 1))
        {
            QUASAR_ENGINE_ERROR("Cannot create an occlusion culling");
            return nullptr;
        }
        return culling;
    }

    void OcclusionCulling::BuildPyramid(const Framebuffer& depth)
    {
        const FramebufferSpecification& specification = depth.GetSpecification();
        if (specification.Samples != 1 || std::ranges::find(specification.Attachments, FramebufferFormat::Depth32F) == specification.Attachments.end())
        {
            QUASAR_ENGINE_ERROR("Cannot build a depth pyramid from a framebuffer without a Depth32F attachment of one sample per pixel");
            return;
        }
        const std::uint32_t width = std::max(specification.Width / 2, 1U);
        const std::uint32_t height = std::max(specification.Height / 2, 1U);
        if (m_Pyramid == nullptr || m_Pyramid->GetSpecification().Width != width || m_Pyramid->GetSpecification().Height != height)
        {
            m_Pyramid = m_Context->CreateTexture2D(
                {.Width = width, .Height = height, .Format = TextureFormat::R32F, .Filter = TextureFilter::Nearest, .Wrap = TextureWrap::ClampToEdge}, {});
            if (m_Pyramid == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot create a depth pyramid of {}x{} pixels", width, height);
                return;
            }
        }

        depth.BindDepthValues(0);
        for (std::uint32_t level = 0; level < m_Pyramid->GetLevelCount(); ++level)
        {
            if (level > 0)
            {
                m_Pyramid->Bind(0);
            }
            m_PyramidShader->SetInt("u_SourceLevel", level > 0 ? static_cast<int>(level) - 1 : 0);
            m_Pyramid->BindImage(0, level);
            const std::uint32_t levelWidth = std::max(width >> level, 1U);
            const std::uint32_t levelHeight = std::max(height >> level, 1U);
            m_Context->DispatchCompute(*m_PyramidShader, {DivideRoundingUp(levelWidth, PyramidGroupSize), DivideRoundingUp(levelHeight, PyramidGroupSize), 1});
        }
    }

    void OcclusionCulling::Cull(Renderer& renderer, const glm::mat4& viewProjection, std::span<const OcclusionGroup> groups)
    {
        m_Culled.assign(groups.begin(), groups.end());
        if (groups.empty())
        {
            return;
        }
        if (m_Pyramid == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot test instances against a depth pyramid before building it: all of them are drawn");
        }

        std::size_t objects = 0;
        std::optional<std::uint32_t> first;
        for (OcclusionGroup& group : m_Culled)
        {
            if (group.Mesh == nullptr || group.First.Frame != m_Context->GetFrameNumber())
            {
                QUASAR_ENGINE_ERROR("Cannot test instances without a mesh or placed in another frame");
                group.Count = 0;
            }
            objects = std::max(objects, std::size_t{group.First.Index} + group.Count);
            std::optional<BoundingBox> bounds;
            const IndexBuffer* indices = nullptr;
            if (group.Mesh != nullptr)
            {
                bounds = group.Mesh->GetBounds();
                indices = group.Mesh->GetVertexArray().GetIndexBuffer();
            }
            const std::optional<std::uint32_t> index = m_Groups->Add(GroupData{.Min = glm::vec4(bounds ? bounds->Min : glm::vec3(0.0f), 0.0f),
                                                                               .Max = glm::vec4(bounds ? bounds->Max : glm::vec3(0.0f), 0.0f),
                                                                               .First = group.First.Index,
                                                                               .Count = group.Count,
                                                                               .IndexCount = indices != nullptr ? indices->GetCount() : 0,
                                                                               .Tested = bounds.has_value() && m_Pyramid != nullptr ? 1U : 0U});
            if (!index)
            {
                m_Culled.clear();
                return;
            }
            first = first.value_or(*index);
        }
        if (!Reserve(m_Culled.size(), objects))
        {
            m_Culled.clear();
            return;
        }

        const auto count = static_cast<std::uint32_t>(m_Culled.size());
        renderer.BindObjects();
        m_Groups->Bind();
        m_Commands->Bind();
        m_Objects->Bind();
        if (m_Pyramid != nullptr)
        {
            m_Pyramid->Bind(0);
        }
        m_CullingShader->SetMat4("u_CullViewProjection", viewProjection);
        m_CullingShader->SetInt("u_GroupCount", static_cast<int>(count));
        m_CullingShader->SetInt("u_FirstGroup", static_cast<int>(first.value_or(0)));
        m_CullingShader->SetInt("u_Levels", m_Pyramid != nullptr ? static_cast<int>(m_Pyramid->GetLevelCount()) : 1);
        m_Context->DispatchCompute(*m_CullingShader, {std::min(count, MaxGroups), DivideRoundingUp(count, MaxGroups), 1});
    }

    IndirectInstances OcclusionCulling::GetInstances(std::uint32_t group) const
    {
        if (group >= m_Culled.size())
        {
            QUASAR_ENGINE_ERROR("Cannot give the instances of the group {}: the last culling tested {} groups", group, m_Culled.size());
            return {};
        }
        const OcclusionGroup& culled = m_Culled[group];
        return {.Objects = m_Objects.get(), .Commands = m_Commands.get(), .Command = group, .First = culled.First, .Count = culled.Count};
    }

    bool OcclusionCulling::Reserve(std::size_t groups, std::size_t objects)
    {
        if (m_Commands == nullptr || m_Commands->GetSize() < groups * CommandSize)
        {
            Scope<StorageBuffer> commands = m_Context->CreateStorageBuffer(std::bit_ceil(groups) * CommandSize, CommandsBinding);
            if (commands == nullptr)
            {
                return false;
            }
            m_Commands = std::move(commands);
        }
        if (m_Objects == nullptr || m_Objects->GetSize() < objects * ObjectSize)
        {
            Scope<StorageBuffer> visible = m_Context->CreateStorageBuffer(std::bit_ceil(std::max<std::size_t>(objects, 1)) * ObjectSize, ObjectsBinding);
            if (visible == nullptr)
            {
                return false;
            }
            m_Objects = std::move(visible);
        }
        return true;
    }
}
