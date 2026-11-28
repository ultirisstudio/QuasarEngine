#include <quasar/renderer/effects/ToneMapper.h>

#include <quasar/log/Log.h>

#include <utility>

namespace Quasar
{
    ToneMapper::ToneMapper(Scope<FullscreenPass> pass, FullscreenProgram program) : m_Pass(std::move(pass)), m_Program(std::move(program)) {}

    Scope<ToneMapper> ToneMapper::Create(GraphicsContext& context)
    {
        FullscreenProgram program = FullscreenProgram::Load(context, "ToneMapping");
        Scope<FullscreenPass> pass = FullscreenPass::Create(context);
        if (!program.IsValid() || pass == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create a tone mapper: its pipeline cannot be created");
            return nullptr;
        }
        return Scope<ToneMapper>(new ToneMapper(std::move(pass), std::move(program)));
    }

    void ToneMapper::Apply(const Framebuffer& source, Framebuffer* target, float exposure, Tonemapping tonemapping)
    {
        m_Program.Shader->SetFloat("u_Exposure", exposure);
        m_Program.Shader->SetInt("u_Tonemapping", static_cast<int>(tonemapping));
        source.BindColorTexture(0, 0);
        m_Pass->Draw(*m_Program.Pipeline, target);
    }
}
