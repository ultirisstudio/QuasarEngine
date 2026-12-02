#pragma once

/// \file
/// \brief A grid of light probes in a box, which keep the diffuse light that reaches them.
/// \author Kurogenshi
/// \date 2026-12-01

#include <quasar/core/Base.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace Quasar
{
    /// @brief A grid of probes placed over a box, see IrradianceVolume::Cover().
    struct IrradianceGrid
    {
        BoundingBox Bounds;       ///< The box of the probes, to give to IrradianceVolume::Create().
        glm::uvec3 Resolution{1}; ///< The number of probes along each axis, to give to IrradianceVolume::Create().
        BoundingBox Cells;        ///< The box filled by the cells around the probes, which holds the covered box.

        /// @brief Compares the boxes and the resolution.
        bool operator==(const IrradianceGrid&) const = default;
    };

    /// @brief A grid of light probes in a box, each of which keeps the diffuse light that reaches it from every
    /// direction, so that the surfaces inside the box are lit by what surrounds them instead of by the environment
    /// alone: a room is dark where the walls hide the sky, and a red wall tints the floor next to it.
    ///
    /// The probes are at the corners of the cells of the grid, from the minimum to the maximum of the box, or at its
    /// center along an axis of one probe. Each probe is baked from the 6 faces of a cube drawn around it, see
    /// AddFace(), and keeps their light as spherical harmonics, as the diffuse light of an Environment. A probe that sees
    /// mostly the back of the triangles is inside a mesh: it is left out, and the probes around it light the surfaces.
    ///
    /// The Renderer reads the probes, see SceneLightProbes. Each surface inside the box blends the 8 probes around it,
    /// from a point moved a quarter of a cell along its normal, so that the probes behind the surface do not light it.
    /// The probes light the box and half a cell around it, as far as their own cells reach, and fade into the environment
    /// over the next half cell, so a box a little smaller than a room keeps its probes out of the walls and still lights
    /// them.
    class IrradianceVolume
    {
    public:
        /// The most probes of a volume.
        static constexpr std::uint32_t MaxProbes = 4096;
        /// The smallest distance between two probes placed by Cover().
        static constexpr float MinSpacing = 0.25f;

        /// @brief Places probes about a distance apart over a box, for example the box of the meshes of a scene.
        ///
        /// The box is cut into cubic cells, aligned on the multiples of the distance in the world, and a probe is
        /// placed at the center of each cell. A box that moves a little inside its cells keeps the same grid, and no
        /// probe lies on a floor or a wall placed at a multiple of the distance. A side of the box less than a
        /// thousandth of a cell past a multiple, as left by the rounding of a rotation, stays at that multiple. A box
        /// of size 0 along an axis gets one cell along it. A box that needs more than MaxProbes cells gets a longer
        /// distance, until they fit.
        /// @param box The box to cover.
        /// @param spacing The distance between two probes, raised to MinSpacing.
        /// @return The grid, whose cells hold the box.
        static IrradianceGrid Cover(const BoundingBox& box, float spacing);

        /// @brief Creates a volume whose probes are not baked yet, which the Renderer ignores until EndCapture().
        /// @param context The context that creates the textures and the buffers.
        /// @param bounds The box, in the world. A box whose maximum is not above its minimum along each axis is refused.
        /// @param resolution The number of probes along each axis, at least 1, and at most MaxProbes in all.
        /// @return The volume, or nullptr if the box or the resolution is refused, or if its shaders, its texture or its
        /// buffer cannot be created. The reason is logged as an engine error.
        [[nodiscard]] static Scope<IrradianceVolume> Create(GraphicsContext& context, const BoundingBox& bounds, const glm::uvec3& resolution);

        ~IrradianceVolume() = default;

        IrradianceVolume(const IrradianceVolume&) = delete;
        IrradianceVolume& operator=(const IrradianceVolume&) = delete;
        IrradianceVolume(IrradianceVolume&&) = delete;
        IrradianceVolume& operator=(IrradianceVolume&&) = delete;

        /// @brief Returns the box, in the world.
        const BoundingBox& GetBounds() const { return m_Bounds; }

        /// @brief Returns the number of probes along each axis.
        const glm::uvec3& GetResolution() const { return m_Resolution; }

        /// @brief Returns the number of probes, numbered along x first, then y, then z.
        std::uint32_t GetProbeCount() const { return m_Resolution.x * m_Resolution.y * m_Resolution.z; }

        /// @brief Returns the position of a probe in the world, or the center of the box for a probe that does not exist.
        glm::vec3 GetProbePosition(std::uint32_t probe) const;

        /// @brief Returns the size of a cell between two probes along each axis, or the size of the box along an axis of
        /// one probe.
        glm::vec3 GetCellSize() const;

        /// @brief Starts a new bake of the probes, which keep their previous light until EndCapture().
        void BeginCapture();

        /// @brief Adds the light of one face of the cube around a probe.
        /// @param probe The probe. A probe that does not exist is refused with an engine error.
        /// @param face The face, from 0 to 5, as in Camera::ForCubeFace(). Another face is refused with an engine error,
        /// and a face added twice keeps the last one.
        /// @param radiance The framebuffer of the face, of one sample per pixel, whose first color attachment holds the
        /// linear light seen in each direction, of format FramebufferFormat::Rgba16F.
        /// @param visibility A framebuffer of one sample per pixel, of the same view, whose first color attachment holds 1
        /// where the front of a triangle or nothing is seen, and 0 where the back of a triangle is seen.
        /// @param viewProjection The matrix of the camera of the face, which must see the face as Camera::ForCubeFace()
        /// does.
        void AddFace(std::uint32_t probe, std::uint32_t face, const Framebuffer& radiance, const Framebuffer& visibility, const glm::mat4& viewProjection);

        /// @brief Ends the bake: each probe keeps the light of the faces added since BeginCapture(), which the Renderer
        /// reads from then on. A face that was not added counts as black, and as the front of the triangles, so a bake
        /// without faces makes probes that keep the surfaces black, for example to bake the light that comes straight
        /// from the lights first.
        void EndCapture();

        /// @brief Returns true once a bake has ended.
        bool IsBaked() const { return m_Baked; }

        /// @brief Returns the texture of the probes, of format TextureFormat::Rgba16F, which the shaders read. It holds 7
        /// blocks of the resolution one after the other along z. A probe keeps there its 9 coefficients of
        /// SphericalHarmonics::GetDiffuseCoefficients() in rgb, one after the other, followed by 1 if it is kept or 0 if
        /// it is left out, all multiplied by that last value.
        Texture3D& GetMap() { return *m_Map; }

        /// @copydoc GetMap()
        const Texture3D& GetMap() const { return *m_Map; }

    private:
        IrradianceVolume(GraphicsContext& context, const BoundingBox& bounds, const glm::uvec3& resolution, Scope<Shader> projection, Scope<Shader> store,
                         Scope<StorageBuffer> captures, Scope<Texture3D> map);

        GraphicsContext* m_Context;
        BoundingBox m_Bounds;
        glm::uvec3 m_Resolution;
        Scope<Shader> m_Projection;
        Scope<Shader> m_Store;
        Scope<StorageBuffer> m_Captures;
        Scope<Texture3D> m_Map;
        bool m_Baked = false;
    };
}
