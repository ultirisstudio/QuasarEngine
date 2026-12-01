#include <quasar/renderer/lighting/ReflectionProbes.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/lighting/Environment.h>

#include <glm/vec3.hpp>

#include <algorithm>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t FaceCount = 6;
        constexpr std::uint32_t GroupSize = 8;
        constexpr std::uint32_t FaceSlot = 0;
        constexpr std::uint32_t CubeUnit = 0;
    }

    ReflectionProbes::ReflectionProbes(GraphicsContext& context, Scope<Shader> copy, Scope<TextureCube> map)
        : m_Context(&context), m_Copy(std::move(copy)), m_Map(std::move(map)), m_RoughLevel(std::min(Environment::MaxRoughLevel, m_Map->GetLevelCount() - 1))
    {
    }

    Scope<ReflectionProbes> ReflectionProbes::Create(GraphicsContext& context)
    {
        Scope<Shader> copy = LoadEngineShader(context, "CaptureFace");
        Scope<TextureCube> map = context.CreateTextureCube({.Size = Size, .Format = TextureFormat::Rgba16F, .Mipmaps = true, .Layers = MaxProbes});
        if (copy == nullptr || map == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create the reflection probes");
            return nullptr;
        }
        return Scope<ReflectionProbes>(new ReflectionProbes(context, std::move(copy), std::move(map)));
    }

    void ReflectionProbes::BeginCapture()
    {
        m_Capture = m_Context->CreateTextureCube({.Size = Size, .Format = TextureFormat::Rgba16F, .Mipmaps = true});
    }

    void ReflectionProbes::AddFace(std::uint32_t face, const Framebuffer& radiance, const Camera& camera)
    {
        if (m_Capture == nullptr || face >= FaceCount)
        {
            QUASAR_ENGINE_ERROR("Cannot add the face {} of a reflection probe: it needs a face from 0 to 5, after BeginCapture()", face);
            return;
        }
        radiance.BindColorTexture(0, FaceSlot);
        m_Capture->BindImage(CubeUnit, 0);
        m_Copy->SetMat4("u_ViewProjection", camera.GetViewProjection());
        m_Copy->SetVec3("u_Position", camera.GetPosition());
        m_Copy->SetInt("u_FaceIndex", static_cast<int>(face));
        constexpr std::uint32_t groups = (Size + GroupSize - 1) / GroupSize;
        m_Context->DispatchCompute(*m_Copy, {groups, groups, 1});
    }

    void ReflectionProbes::EndCapture(std::uint32_t index, const ReflectionProbe& probe)
    {
        if (m_Capture == nullptr || index >= MaxProbes || index > m_Count)
        {
            m_Capture.reset();
            QUASAR_ENGINE_ERROR("Cannot keep a reflection probe at the index {}: it needs an index up to {} and below {}, after BeginCapture()", index, m_Count,
                                MaxProbes);
            return;
        }
        m_Capture->GenerateMipmaps();
        const Scope<Environment> blurred = Environment::Create(*m_Context, std::move(m_Capture));
        if (blurred == nullptr)
        {
            return;
        }
        m_Map->CopyFrom(blurred->GetReflections(), index);
        m_Probes.at(index) = probe;
        m_Count = std::max(m_Count, index + 1);
    }
}
