#pragma once

/// \file
/// \brief The shaders of the engine resources, such as the ones of the effects and of the default pipelines.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>

#include <optional>
#include <string_view>

namespace Quasar
{
    /// @brief Reads the shader file `shaders/<name>.glsl` of the engine resources, with its includes. See
    /// GetEngineResourcesDirectory() and ShaderSpecification::FromFile().
    /// @param name The name of the file, without its extension, such as "PBR".
    /// @return The specification, or nullopt if the file cannot be read. The reason is logged as an engine error.
    [[nodiscard]] std::optional<ShaderSpecification> ReadEngineShader(std::string_view name);

    /// @brief Reads a shader of the engine resources with ReadEngineShader() and creates it.
    /// @param context The context that creates the shader.
    /// @param name The name of the file, without its extension, such as "Skybox".
    /// @return The shader, or nullptr if the file cannot be read or the shader cannot be created. The reason is logged as
    /// an engine error.
    [[nodiscard]] Scope<Shader> LoadEngineShader(GraphicsContext& context, std::string_view name);
}
