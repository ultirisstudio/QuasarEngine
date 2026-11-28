#pragma once

/// \file
/// \brief An ImGui view of the performance of the application: the time of its frames, of its sections and what it drew.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Window.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/time/Timestep.h>

#include <array>
#include <cstddef>

namespace Quasar
{
    /// @brief Keeps the time of the last frames and draws them in ImGui, with the times of the sections of the
    /// FrameProfiler and the statistics of the graphics context and of a SceneRenderer.
    class PerformanceMonitor
    {
    public:
        /// The number of frames whose times are kept.
        static constexpr std::size_t HistorySize = 240;

        /// @brief The times of the frames kept, in milliseconds, 0 before the first one.
        struct FrameTimes
        {
            float Average = 0.0f; ///< The average time.
            float Fastest = 0.0f; ///< The shortest time.
            float Slowest = 0.0f; ///< The longest time.
        };

        /// @brief Keeps the time of a frame, replacing the oldest one after HistorySize frames. The first frame is not
        /// kept, because it holds the loading of the application.
        void Record(Timestep timestep);

        /// @brief Returns the times of the frames kept.
        FrameTimes GetFrameTimes() const;

        /// @brief Draws, in the current ImGui window, the frames per second and a graph of the frame times, then, with a
        /// graphics context, the times of the sections and what limits the frame, the statistics of the scene renderer
        /// and the commands of the last frame.
        /// @param window The window, whose graphics context and VSync are read.
        /// @param renderer The scene renderer whose statistics are shown, or nullptr.
        void Draw(const Window& window, const SceneRenderer* renderer) const;

    private:
        void DrawFrameTimes(const FrameTimes& times) const;

        std::array<float, HistorySize> m_History{};
        std::size_t m_Next = 0;
        std::size_t m_Count = 0;
        bool m_Started = false;
    };
}
