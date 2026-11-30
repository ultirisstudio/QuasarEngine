#pragma once

/// \file
/// \brief What the volume of the fog of a view keeps from one frame to the next.
/// \author Kurogenshi
/// \date 2026-11-30

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Fog.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>

namespace Quasar
{
    class FogVolume;

    /// @brief What the volume of the fog of one view keeps from one frame to the next, so that each frame blends with the
    /// previous ones. See SceneLights::FogHistory.
    ///
    /// With a history, the Renderer moves the point that each cell of the volume lights by a different part of the cell
    /// at each frame, and keeps a small share of the new frame, blended with the cells of the previous frame seen from
    /// where the camera was then. The first frame, without a previous one, lights the centers of the cells. Over a few
    /// frames, each cell holds the light of many points, so the edges of the shadows in the fog become smooth and stay
    /// still while the camera moves. A change of the settings of the fog forgets the previous frames. Each view, such as
    /// each SceneRenderer, must have its own history.
    class FogHistory
    {
    public:
        /// @brief Creates an empty history, with the 3D textures of two volumes of FogVolumeSize cells.
        /// @return The history, or nullptr if the textures cannot be created. The reason is logged as an engine error.
        static Scope<FogHistory> Create(GraphicsContext& context);

        ~FogHistory() = default;

        FogHistory(const FogHistory&) = delete;
        FogHistory& operator=(const FogHistory&) = delete;
        FogHistory(FogHistory&&) = delete;
        FogHistory& operator=(FogHistory&&) = delete;

        /// @brief Forgets the previous frames, for example after the camera jumps to another place. The next frame of
        /// the volume is then computed alone.
        void Reset() { m_Valid = false; }

        /// @brief Returns true if the history holds a previous frame to blend with.
        bool IsValid() const { return m_Valid; }

    private:
        friend class FogVolume;

        explicit FogHistory(std::array<Scope<Texture3D>, 2> volumes);

        std::array<Scope<Texture3D>, 2> m_Volumes;
        std::uint32_t m_Latest = 0;
        std::uint32_t m_Frame = 0;
        bool m_Valid = false;
        glm::mat4 m_ViewProjection{1.0f};
        glm::vec4 m_DepthRow{0.0f};
        glm::vec2 m_Slices{0.0f};
        HeightFog m_Fog{};
    };
}
