#pragma once

/// \file
/// \brief Reflection probes: what surrounds a few places of a scene, which the surfaces near them reflect.
/// \author Kurogenshi
/// \date 2026-12-01

#include <quasar/core/Base.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace Quasar
{
    /// @brief A place of a scene whose surroundings the surfaces inside its box reflect.
    struct ReflectionProbe
    {
        glm::vec3 Position{0.0f};                                         ///< The point from which the surroundings are seen, in the world.
        BoundingBox Box{.Min = glm::vec3(-5.0f), .Max = glm::vec3(5.0f)}; ///< The box of the surfaces that reflect the probe, in the world.
        float BlendDistance = 1.0f;                                       ///< The distance outside the box over which the probe fades out.
        float Intensity = 1.0f;                                           ///< The factor of the reflected light.

        /// @brief Compares all the settings.
        bool operator==(const ReflectionProbe&) const = default;
    };

    /// @brief Up to MaxProbes reflection probes, each of which keeps what surrounds a point, blurred as the surfaces of
    /// each roughness reflect it, so that the surfaces near it reflect the scene instead of only the environment.
    ///
    /// A probe is baked from the 6 faces of a cube drawn around its point, see AddFace(), which are blurred as the
    /// reflections of an Environment. The Renderer reads the probes, see SceneLightProbes. A surface inside the box of a
    /// probe, or up to ReflectionProbe::BlendDistance outside of it, reflects it, with its direction corrected by the box: the reflected ray goes to the side
    /// of the box that it meets, seen from the point of the probe, so that the reflections of a room stay in place on its floor. The probes of lower index take
    /// precedence where boxes overlap, so the smaller boxes should come first, and the reflections of the environment fill what they leave.
    class ReflectionProbes
    {
    public:
        static constexpr std::uint32_t MaxProbes = 8; ///< The most probes.
        static constexpr std::uint32_t Size = 128;    ///< The size of the faces of each probe, in pixels.

        /// @brief Creates the probes, with none baked.
        /// @return The probes, or nullptr if their shaders or their textures cannot be created. The reason is logged as
        /// an engine error.
        [[nodiscard]] static Scope<ReflectionProbes> Create(GraphicsContext& context);

        ~ReflectionProbes() = default;

        ReflectionProbes(const ReflectionProbes&) = delete;
        ReflectionProbes& operator=(const ReflectionProbes&) = delete;
        ReflectionProbes(ReflectionProbes&&) = delete;
        ReflectionProbes& operator=(ReflectionProbes&&) = delete;

        /// @brief Starts the bake of one probe, with black faces.
        void BeginCapture();

        /// @brief Adds one face of the cube around the point of the probe being baked.
        /// @param face The face, from 0 to 5. Another face is refused with an engine error.
        /// @param radiance The framebuffer of the face, of one sample per pixel and of Size pixels, whose first color
        /// attachment holds the linear light seen in each direction, of format FramebufferFormat::Rgba16F.
        /// @param camera The camera of the face, Camera::ForCubeFace() at the point of the probe.
        void AddFace(std::uint32_t face, const Framebuffer& radiance, const Camera& camera);

        /// @brief Ends the bake of a probe: its faces are blurred and kept at an index, which the Renderer reads from
        /// then on.
        /// @param index The index, below MaxProbes and at most GetProbes().size(), to replace a probe or to add the next
        /// one. Another index, or a call without BeginCapture(), is refused with an engine error, and the faces added
        /// since BeginCapture() are dropped.
        /// @param probe The place and the box of the probe.
        void EndCapture(std::uint32_t index, const ReflectionProbe& probe);

        /// @brief Forgets all the probes.
        void Clear() { m_Count = 0; }

        /// @brief Returns the baked probes, by index.
        std::span<const ReflectionProbe> GetProbes() const { return std::span(m_Probes).first(m_Count); }

        /// @brief Returns the texture of the probes, an array of MaxProbes cubes of format TextureFormat::Rgba16F, with
        /// the blur of Environment::GetReflections().
        const TextureCube& GetMap() const { return *m_Map; }

        /// @copydoc GetMap()
        TextureCube& GetMap() { return *m_Map; }

        /// @brief Returns the level of the roughest surfaces in GetMap(), as Environment::GetRoughLevel().
        std::uint32_t GetRoughLevel() const { return m_RoughLevel; }

    private:
        ReflectionProbes(GraphicsContext& context, Scope<Shader> copy, Scope<TextureCube> map);

        GraphicsContext* m_Context;
        Scope<Shader> m_Copy;
        Scope<TextureCube> m_Map;
        Scope<TextureCube> m_Capture;
        std::array<ReflectionProbe, MaxProbes> m_Probes{};
        std::uint32_t m_Count = 0;
        std::uint32_t m_RoughLevel = 0;
    };
}
