#pragma once

/// \file
/// \brief The visibility of the sky: how much of the sky each point of a scene sees, from a map of the heights of the
/// scene seen from above.
/// \author Kurogenshi
/// \date 2026-12-03

#include <quasar/core/Base.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Lights.h>

#include <glm/vec3.hpp>

#include <cstdint>

namespace Quasar
{
    /// @brief Settings of the visibility of the sky.
    ///
    /// The map covers a square around the camera, so it works the same way on a small map and on a large one: the points
    /// outside of the square see the whole sky. A larger square reaches further, with less detail for the same
    /// resolution.
    struct SkyVisibilitySettings
    {
        bool Enabled = true;             ///< Whether the roofs hide the sky from the points below them.
        std::uint32_t Resolution = 1024; ///< The width and the height of the map, in pixels.
        float Distance = 64.0f;          ///< The distance from the camera to the sides of the square, in world units.
        float Height = 256.0f;           ///< How far above and below the camera the map sees the scene, in world units.
    };

    /// @brief The camera that draws the map of the visibility of the sky, see ComputeSkyVisibilityCamera().
    struct SkyVisibilityCamera
    {
        Camera View;                  ///< The orthographic camera, looking down.
        std::uint32_t Resolution = 1; ///< The width and the height of the map, SkyVisibilitySettings::Resolution or at least 1.
        float TexelSize = 0.0f;       ///< The size of one pixel of the map, in world units.
        float Top = 0.0f;             ///< The height of the camera, which sees down to Top minus Depth.
        float Depth = 0.0f;           ///< The distance from the camera to its far plane, in world units.
    };

    /// @brief Computes the camera that draws the map of the visibility of the sky around a point.
    ///
    /// The camera looks straight down at a square of SkyVisibilitySettings::Distance around the point. The square moves
    /// only by whole pixels of the map, so that the visibility does not shimmer when the camera moves.
    /// @param position The point, usually the position of the camera of the view.
    /// @param settings The resolution, the distance and the height of the map.
    SkyVisibilityCamera ComputeSkyVisibilityCamera(const glm::vec3& position, const SkyVisibilitySettings& settings);

    /// @brief Finds how much of the sky each point of a scene sees, so that the sky does not light, nor reflect on,
    /// nor brighten the fog of, the places under a roof.
    ///
    /// The scene is drawn from above into a depth map, which gives the height of the highest surface over each pixel,
    /// whatever the side of the surfaces. The heights are then kept in a texture with mipmaps, where each pixel of a
    /// level holds the highest of the four pixels below it. The shaders march over this texture from each point along
    /// several directions, and find in each one the highest angle at which a surface hides the sky: the horizon. The part
    /// of the sky above the horizons, weighted by how much it lights a surface facing up, is the visibility of the point.
    ///
    /// This is the height map of the sky occlusion of Far Cry 4 (McAuley, "Rendering the World of Far Cry 4", GDC 2015),
    /// with a horizon search close to the one of the ambient occlusion of Jimenez et al. ("Practical Real-Time Strategies
    /// for Accurate Indirect Occlusion", 2016). The map holds only the highest surface, so a covered place open on a side,
    /// such as an arcade, sees less of the sky than it should, and the floors of a building see as little as the top one.
    /// The walls are seen from above only by their tops, so a wall without thickness, such as a single quad, hides no sky.
    class SkyVisibility
    {
    public:
        /// @brief Creates a visibility of the sky that draws with a context, which must outlive it.
        /// @return The visibility, or nullptr if its shader cannot be read from the engine resources or if its framebuffer
        /// cannot be created. The reason is logged as an engine error.
        static Scope<SkyVisibility> Create(GraphicsContext& context);

        ~SkyVisibility() = default;

        SkyVisibility(const SkyVisibility&) = delete;
        SkyVisibility& operator=(const SkyVisibility&) = delete;
        SkyVisibility(SkyVisibility&&) = delete;
        SkyVisibility& operator=(SkyVisibility&&) = delete;

        /// @brief Returns the depth map of the size of the camera, cleared, where the scene is drawn from the camera before
        /// Build().
        /// @param camera The camera of the map.
        Framebuffer& BeginDepth(const SkyVisibilityCamera& camera);

        /// @brief Turns the depth drawn since BeginDepth() into the heights that the shaders read, see GetResult().
        /// @param camera The camera that drew the depth.
        void Build(const SkyVisibilityCamera& camera);

        /// @brief Returns the heights built by the last Build() for the shaders, or an empty visibility before it.
        const SceneSkyVisibility& GetResult() const { return m_Result; }

    private:
        SkyVisibility(GraphicsContext& context, Scope<Shader> heights, Scope<Framebuffer> depth);

        GraphicsContext* m_Context;
        Scope<Shader> m_HeightsShader;
        Scope<Framebuffer> m_Depth;
        Scope<Texture2D> m_Heights;
        SceneSkyVisibility m_Result;
    };
}
