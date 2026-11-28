#include <quasar/renderer/EngineShaders.h>

#include <quasar/io/EngineResources.h>
#include <quasar/log/Log.h>

#include <string>

namespace Quasar
{
    std::optional<ShaderSpecification> ReadEngineShader(std::string_view name)
    {
        std::optional<ShaderSpecification> specification =
            ShaderSpecification::FromFile(GetEngineResourcesDirectory() / "shaders" / (std::string(name) + ".glsl"));
        if (!specification)
        {
            QUASAR_ENGINE_ERROR("Cannot read the engine shader '{}'", name);
        }
        return specification;
    }

    Scope<Shader> LoadEngineShader(GraphicsContext& context, std::string_view name)
    {
        const std::optional<ShaderSpecification> specification = ReadEngineShader(name);
        if (!specification)
        {
            return nullptr;
        }
        Scope<Shader> shader = context.CreateShader(*specification);
        if (shader == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create the engine shader '{}'", name);
        }
        return shader;
    }
}
