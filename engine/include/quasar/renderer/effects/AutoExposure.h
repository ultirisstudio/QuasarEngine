#pragma once

/// \file
/// \brief The exposure that follows the brightness of the image, as the eye adapts to the dark and to the light.
/// \author Kurogenshi
/// \date 2026-12-02

#include <quasar/core/Base.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>

#include <cstdint>

namespace Quasar
{
    /// @brief Settings of an AutoExposure.
    struct AutoExposureSettings
    {
        bool Enabled = false; ///< Whether the exposure follows the brightness of the image.
        /// The exposure added to the measured one, in stops: +1 makes the image twice as bright, -1 half as bright.
        float Compensation = 0.0f;
        float MinLuminance = 0.03f; ///< The darkest average luminance that the exposure follows, so a night stays dark.
        float MaxLuminance = 30.0f; ///< The brightest average luminance that the exposure follows.
        /// The share of the pixels, from the darkest, that the measure leaves out, such as the shadows, from 0 to 1.
        float LowPercentile = 0.5f;
        /// The share of the pixels, from the darkest, above which the measure leaves them out, such as the sky and the
        /// highlights, from 0 to 1.
        float HighPercentile = 0.95f;
        /// How fast the exposure rises when the image gets darker, per second. 0 or below follows at once.
        float BrightenSpeed = 1.0f;
        /// How fast the exposure falls when the image gets brighter, per second, usually faster. 0 or below follows at
        /// once.
        float DarkenSpeed = 3.0f;

        /// @brief Compares all the settings.
        bool operator==(const AutoExposureSettings&) const = default;
    };

    /// @brief Measures the brightness of an image on the graphics card, and gives the exposure that brings it to a mid
    /// gray, followed over time.
    ///
    /// A compute shader sorts the luminance of the pixels into BinCount bins of their log2, from MinLog2 to MaxLog2, and
    /// leaves out the black pixels. A second one averages the log2 of the pixels between the two percentiles of
    /// AutoExposureSettings, clamps the result between its luminances, and sets the target exposure so that this
    /// average becomes the mid gray 0.18, multiplied by 2 to the power of the compensation. The exposure moves toward the
    /// target in stops, by 1 - e^(-speed * time) of the way at each Update(). It stays on the graphics card, where the
    /// ToneMapper reads it, so the processor never waits.
    class AutoExposure
    {
    public:
        static constexpr std::uint32_t BinCount = 256; ///< The bins of the luminance, the first for the black pixels.
        static constexpr float MinLog2 = -12.0f;       ///< The log2 of the darkest luminance that the bins tell apart.
        static constexpr float MaxLog2 = 12.0f;        ///< The log2 of the brightest luminance that the bins tell apart.

        /// @brief Creates an auto exposure, which jumps to the target at its first Update().
        /// @return The auto exposure, or nullptr if its shaders or its buffers cannot be created. The reason is logged as
        /// an engine error.
        [[nodiscard]] static Scope<AutoExposure> Create(GraphicsContext& context);

        ~AutoExposure() = default;

        AutoExposure(const AutoExposure&) = delete;
        AutoExposure& operator=(const AutoExposure&) = delete;
        AutoExposure(AutoExposure&&) = delete;
        AutoExposure& operator=(AutoExposure&&) = delete;

        /// @brief Measures an image and moves the exposure toward its target.
        /// @param image The framebuffer of the image in linear colors, whose first color attachment is read. With several
        /// samples per pixel, the image comes from its last Unbind().
        /// @param settings The settings, whose Enabled is not read.
        /// @param deltaTime The time since the previous Update(), in seconds.
        void Update(const Framebuffer& image, const AutoExposureSettings& settings, float deltaTime);

        /// @brief Makes the next Update() jump to the target, for example after a cut to another place.
        void Reset() { m_Reset = true; }

        /// @brief Returns the storage buffer that holds the exposure, a `float` followed by the measured luminance, which
        /// the ToneMapper multiplies the colors by. It holds 0 before the first Update().
        StorageBuffer& GetExposure() { return *m_Exposure; }

        /// @brief Reads the exposure back from the graphics card. It waits for the graphics card, so it is meant for the
        /// tests and the tools, not for each frame.
        float ReadExposure() const;

        /// @brief Reads the average luminance measured at the last Update() back from the graphics card, clamped by the
        /// settings. It waits for the graphics card, as ReadExposure().
        float ReadLuminance() const;

    private:
        AutoExposure(GraphicsContext& context, Scope<Shader> histogram, Scope<Shader> average, Scope<StorageBuffer> bins, Scope<StorageBuffer> exposure);

        GraphicsContext* m_Context;
        Scope<Shader> m_Histogram;
        Scope<Shader> m_Average;
        Scope<StorageBuffer> m_Bins;
        Scope<StorageBuffer> m_Exposure;
        bool m_Reset = true;
    };
}
