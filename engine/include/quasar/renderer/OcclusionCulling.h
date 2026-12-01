#pragma once

/// \file
/// \brief Keeps the instances of meshes that are not hidden behind the depth of a view.
/// \author Kurogenshi
/// \date 2026-11-30

#include <quasar/core/Base.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/mesh/Mesh.h>

#include <glm/mat4x4.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace Quasar
{
    /// @brief Instances of a mesh that OcclusionCulling tests together, usually the ones of one draw.
    struct OcclusionGroup
    {
        /// The mesh, whose bounds are tested at the place of each instance. The instances of a mesh without bounds are
        /// always kept.
        const Quasar::Mesh* Mesh = nullptr;
        PlacedObject First;      ///< The first instance, given by Renderer::PlaceObject() in the current frame.
        std::uint32_t Count = 0; ///< The number of instances, placed one after the other from First.
    };

    /// @brief Keeps the instances of meshes that are not hidden behind the depth of a view, so that the draws skip the
    /// ones behind a wall.
    ///
    /// BuildPyramid() makes, from the depth of the view, a pyramid of textures of format TextureFormat::R32F: each
    /// level is half the size of the previous one, and each of its pixels holds the farthest depth of the pixels of the
    /// view that it covers, from half the size of the view down to 1 pixel. Cull() then tests, in a compute shader, the
    /// bounding box of each instance seen from the camera: it reads the pyramid at the level where the box covers at most
    /// 2 x 2 pixels, and keeps the instance if the nearest point of the box is not behind the farthest depth there. The
    /// kept instances of each group are drawn with Renderer::Submit() and GetInstances(), without waiting for the
    /// graphics card. An instance that crosses the near plane of the camera is always kept.
    ///
    /// The test is conservative: it keeps some hidden instances, but it never drops a visible one, as long as the depth
    /// holds the meshes in front of it. Each view, such as each SceneRenderer, must have its own culling.
    class OcclusionCulling
    {
    public:
        /// @brief Creates an occlusion culling, without a pyramid until BuildPyramid().
        /// @return The culling, or nullptr if its shaders cannot be read from the engine resources or compiled, or if its
        /// buffers cannot be created. The reason is logged as an engine error.
        [[nodiscard]] static Scope<OcclusionCulling> Create(GraphicsContext& context);

        ~OcclusionCulling() = default;

        OcclusionCulling(const OcclusionCulling&) = delete;
        OcclusionCulling& operator=(const OcclusionCulling&) = delete;
        OcclusionCulling(OcclusionCulling&&) = delete;
        OcclusionCulling& operator=(OcclusionCulling&&) = delete;

        /// @brief Builds the pyramid from the depth of a view.
        /// @param depth The framebuffer of the view, of one sample per pixel and with a FramebufferFormat::Depth32F
        /// attachment. Another framebuffer is refused with an engine error, and the pyramid is not changed.
        void BuildPyramid(const Framebuffer& depth);

        /// @brief Tests the instances of groups against the pyramid, and writes the instances to draw of each group for
        /// GetInstances(). Without a pyramid, all the instances are kept and an engine error is logged.
        /// @param renderer The renderer that placed the instances.
        /// @param viewProjection The matrix that projects the world onto the view, Camera::GetViewProjection().
        /// @param groups The groups, whose instances must have been placed in the current frame. A group placed in
        /// another frame keeps no instance and logs an engine error.
        void Cull(Renderer& renderer, const glm::mat4& viewProjection, std::span<const OcclusionGroup> groups);

        /// @brief Returns the kept instances of a group of the last Cull(), for Renderer::Submit().
        /// @param group The index of the group in the groups of the last Cull(). Another index logs an engine error, and
        /// gives instances that Renderer::Submit() refuses.
        IndirectInstances GetInstances(std::uint32_t group) const;

        /// @brief Returns the pyramid, or nullptr before BuildPyramid(). Its level 0 is half the size of the depth,
        /// rounded down and at least 1 pixel, and its pixels follow the ones of the depth, from the bottom row.
        const Texture2D* GetPyramid() const { return m_Pyramid.get(); }

    private:
        OcclusionCulling(GraphicsContext& context, Scope<Shader> pyramidShader, Scope<Shader> cullingShader, Scope<FrameStorageBuffer> groups);

        bool Reserve(std::size_t groups, std::size_t objects);

        GraphicsContext* m_Context;
        Scope<Shader> m_PyramidShader;
        Scope<Shader> m_CullingShader;
        Scope<FrameStorageBuffer> m_Groups;
        Scope<StorageBuffer> m_Commands;
        Scope<StorageBuffer> m_Objects;
        Scope<Texture2D> m_Pyramid;
        std::vector<OcclusionGroup> m_Culled;
    };
}
