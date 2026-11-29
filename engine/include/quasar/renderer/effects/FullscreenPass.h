#pragma once

/// \file
/// \brief Draws one triangle that covers a whole framebuffer, the base of the image effects.
/// \author Kurogenshi
/// \date 2026-11-21

#include <quasar/core/Base.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/VertexArray.h>

#include <string_view>

namespace Quasar
{
    /// @brief Draws one triangle that covers a whole target, so that a fragment shader runs once per pixel, for example
    /// to process the image of a previous pass.
    ///
    /// The triangle has no vertex buffer: the vertex stage places its 3 vertices from `gl_VertexID`. The engine shaders
    /// include this stage with:
    /// ```glsl
    /// #type vertex
    /// #version 450 core
    /// #include "include/FullscreenTriangle.glsl"
    /// ```
    /// The pipeline should have no depth test, no depth write and no culling, as the ones of FullscreenProgram.
    class FullscreenPass
    {
    public:
        /// @brief Creates a fullscreen pass that draws with a context, which must outlive it.
        /// @return The pass, or nullptr if its vertex array cannot be created. The reason is logged as an engine error.
        static Scope<FullscreenPass> Create(GraphicsContext& context);

        ~FullscreenPass() = default;

        FullscreenPass(const FullscreenPass&) = delete;
        FullscreenPass& operator=(const FullscreenPass&) = delete;
        FullscreenPass(FullscreenPass&&) = delete;
        FullscreenPass& operator=(FullscreenPass&&) = delete;

        /// @brief Draws the triangle with a pipeline over a whole target.
        /// @param pipeline The pipeline, whose shader and textures are already set.
        /// @param target The framebuffer to draw into, or nullptr for the window. The window is bound again afterwards.
        void Draw(Pipeline& pipeline, Framebuffer* target);

        /// @brief Returns the context that the pass draws with.
        GraphicsContext& GetContext() const { return *m_Context; }

    private:
        FullscreenPass(GraphicsContext& context, Scope<VertexArray> emptyVertexArray);

        GraphicsContext* m_Context;
        Scope<VertexArray> m_EmptyVertexArray;
    };

    /// @brief A shader of the engine resources and the pipeline that draws it with a FullscreenPass: no depth test, no
    /// depth write and no culling.
    struct FullscreenProgram
    {
        Scope<Quasar::Shader> Shader;     ///< The shader, whose uniforms are set before each draw.
        Scope<Quasar::Pipeline> Pipeline; ///< The pipeline to give to FullscreenPass::Draw().

        /// @brief Loads the shader `shaders/<name>.glsl` of the engine resources and creates its pipeline. See
        /// LoadEngineShader().
        /// @param context The context that creates the shader and the pipeline.
        /// @param name The name of the file, without its extension.
        /// @param blending How the colors are written into the target.
        /// @return The program, which is not valid if its shader or its pipeline cannot be created. The reason is logged
        /// as an engine error.
        [[nodiscard]] static FullscreenProgram Load(GraphicsContext& context, std::string_view name, BlendMode blending = BlendMode::None);

        /// @brief Returns true if the shader and the pipeline were created.
        bool IsValid() const { return Pipeline != nullptr; }
    };
}
