#include <quasar/imgui/GraphicsSettings.h>

#include <quasar/renderer/effects/Bloom.h>
#include <quasar/renderer/effects/PostProcessing.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

namespace Quasar
{
    namespace
    {
        void DrawVideoOptions(Window& window)
        {
            ImGui::SeparatorText("Video");
            bool fullscreen = window.IsFullscreen();
            if (ImGui::Checkbox("Fullscreen", &fullscreen))
            {
                window.SetFullscreen(fullscreen);
            }
            bool vsync = window.IsVSync();
            if (ImGui::Checkbox("VSync", &vsync))
            {
                window.SetVSync(vsync);
            }
        }

        void DrawAmbientOcclusionOptions(AmbientOcclusionSettings& settings)
        {
            ImGui::Checkbox("Ambient occlusion", &settings.Enabled);
            if (!settings.Enabled)
            {
                return;
            }
            ImGui::Indent();
            constexpr std::array<const char*, 4> samples{"8", "16", "32", "64"};
            int quality = std::clamp(std::countr_zero(settings.Samples) - 3, 0, 3);
            if (ImGui::Combo("AO samples", &quality, samples.data(), static_cast<int>(samples.size())))
            {
                settings.Samples = 8U << static_cast<unsigned>(quality);
            }
            ImGui::Checkbox("AO half resolution", &settings.HalfResolution);
            ImGui::SliderFloat("AO radius", &settings.Radius, 0.1f, 2.0f, "%.2f");
            ImGui::SliderFloat("AO intensity", &settings.Intensity, 0.0f, 4.0f, "%.2f");
            ImGui::SliderFloat("AO on direct light", &settings.DirectLightingStrength, 0.0f, 1.0f, "%.2f");
            ImGui::Unindent();
        }

        void DrawLightProbeOptions(LightProbeSettings& settings, bool baking)
        {
            ImGui::Checkbox("Automatic light probes", &settings.AutomaticVolume);
            if (settings.AutomaticVolume)
            {
                ImGui::Indent();
                ImGui::SliderFloat("Probe spacing", &settings.Spacing, 0.5f, 8.0f, "%.1f m");
                auto bounces = static_cast<int>(settings.Bounces);
                if (ImGui::SliderInt("Light bounces", &bounces, 1, 4))
                {
                    settings.Bounces = static_cast<std::uint32_t>(bounces);
                }
                ImGui::Unindent();
            }
            ImGui::SliderFloat("Bake time per frame", &settings.FrameBudget, 0.0f, 16.0f, "%.1f ms");
            if (baking)
            {
                ImGui::TextUnformatted("Baking the light probes");
            }
        }

        void DrawQualityOptions(SceneRendererSettings& settings, bool baking)
        {
            ImGui::SeparatorText("Quality");
            constexpr std::array<const char*, 4> antialiasing{"Off", "2x", "4x", "8x"};
            int level = std::min(std::countr_zero(settings.Samples), 3);
            if (ImGui::Combo("Antialiasing", &level, antialiasing.data(), static_cast<int>(antialiasing.size())))
            {
                settings.Samples = 1U << static_cast<unsigned>(level);
            }
            ImGui::Checkbox("Occlusion culling", &settings.OcclusionCulling);
            ImGui::Checkbox("Shadows", &settings.Shadows.Enabled);
            constexpr std::array<const char*, 4> resolutions{"512", "1024", "2048", "4096"};
            int resolution = std::clamp(std::countr_zero(settings.Shadows.Resolution) - 9, 0, 3);
            if (ImGui::Combo("Shadow quality", &resolution, resolutions.data(), static_cast<int>(resolutions.size())))
            {
                settings.Shadows.Resolution = 512U << static_cast<unsigned>(resolution);
            }
            ImGui::SliderFloat("Shadow distance", &settings.Shadows.Distance, 5.0f, 100.0f, "%.0f");
            if (ImGui::TreeNode("Shadow biases"))
            {
                ImGui::SliderFloat("Depth bias", &settings.Shadows.DepthBias, 0.0f, 0.005f, "%.4f");
                ImGui::SliderFloat("Normal bias", &settings.Shadows.NormalBias, 0.0f, 4.0f, "%.2f");
                ImGui::TreePop();
            }
            DrawAmbientOcclusionOptions(settings.AmbientOcclusion);
            ImGui::Checkbox("Volumetric fog", &settings.FogVolume.Enabled);
            if (settings.FogVolume.Enabled)
            {
                ImGui::Indent();
                ImGui::SliderFloat("Fog volume distance", &settings.FogVolume.Distance, 8.0f, 200.0f, "%.0f");
                ImGui::Unindent();
            }
            DrawLightProbeOptions(settings.LightProbes, baking);

            ImGui::SeparatorText("Image");
            ImGui::SliderFloat("Exposure", &settings.Exposure, 0.1f, 4.0f, "%.2f");
            ImGui::Checkbox("Auto exposure", &settings.AutoExposure.Enabled);
            if (settings.AutoExposure.Enabled)
            {
                ImGui::Indent();
                ImGui::SliderFloat("Compensation", &settings.AutoExposure.Compensation, -4.0f, 4.0f, "%.1f EV");
                ImGui::SliderFloat("Darkest scene", &settings.AutoExposure.MinLuminance, 0.001f, 1.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
                ImGui::SliderFloat("Brightest scene", &settings.AutoExposure.MaxLuminance, 1.0f, 1000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
                ImGui::SliderFloat("Brighten speed", &settings.AutoExposure.BrightenSpeed, 0.0f, 10.0f, "%.1f");
                ImGui::SliderFloat("Darken speed", &settings.AutoExposure.DarkenSpeed, 0.0f, 10.0f, "%.1f");
                ImGui::Unindent();
            }
            constexpr std::array<const char*, 5> tonemaps{"None", "Reinhard", "ACES", "AgX", "PBR Neutral"};
            int tonemap = static_cast<int>(settings.Tonemap);
            ImGui::Combo("Tonemapping", &tonemap, tonemaps.data(), static_cast<int>(tonemaps.size()));
            settings.Tonemap = static_cast<Tonemapping>(tonemap);
        }

        void DrawBloomOptions(Bloom& bloom)
        {
            ImGui::Indent();
            BloomSettings settings = bloom.GetSettings();
            ImGui::SliderFloat("Bloom intensity", &settings.Intensity, 0.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Bloom threshold", &settings.Threshold, 0.0f, 4.0f, "%.2f");
            ImGui::SliderFloat("Bloom soft knee", &settings.SoftKnee, 0.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Bloom radius", &settings.Radius, 0.0f, 2.0f, "%.2f");
            bloom.SetSettings(settings);
            ImGui::Unindent();
        }

        void DrawEffectOptions(const PostProcessStack& effects)
        {
            ImGui::SeparatorText("Effects");
            if (effects.GetEffects().empty())
            {
                ImGui::BeginDisabled();
                ImGui::TextUnformatted("No effects");
                ImGui::EndDisabled();
            }
            for (const Scope<PostProcessEffect>& effect : effects.GetEffects())
            {
                bool enabled = effect->IsEnabled();
                if (ImGui::Checkbox(effect->GetName().c_str(), &enabled))
                {
                    effect->SetEnabled(enabled);
                }
                if (auto* bloom = dynamic_cast<Bloom*>(effect.get()); bloom != nullptr && enabled)
                {
                    DrawBloomOptions(*bloom);
                }
            }
        }
    }

    void DrawGraphicsSettings(Window& window, SceneRenderer* renderer)
    {
        DrawVideoOptions(window);
        if (renderer != nullptr)
        {
            SceneRendererSettings settings = renderer->GetSettings();
            DrawQualityOptions(settings, renderer->IsBakingLightProbes());
            DrawEffectOptions(renderer->GetPostProcessing());
            renderer->SetSettings(settings);
        }
    }
}
