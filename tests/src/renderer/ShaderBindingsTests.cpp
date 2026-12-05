#include <quasar/renderer/ShaderBindings.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>

namespace Bindings = Quasar::ShaderBindings;

TEST_CASE("The renderer fills its uniform blocks, and leaves the others to the materials")
{
    for (const std::uint32_t binding : {Bindings::Camera, Bindings::Lights, Bindings::LightGrid})
    {
        CAPTURE(binding);
        CHECK(Bindings::IsFilledByRenderer(binding));
    }
    for (const std::uint32_t binding : {Bindings::Material, Bindings::Objects, 4U, 6U, 7U})
    {
        CAPTURE(binding);
        CHECK_FALSE(Bindings::IsFilledByRenderer(binding));
    }
}

TEST_CASE("The renderer binds its texture slots, and leaves the others to the materials")
{
    for (const std::uint32_t slot :
         {Bindings::SkyHeightMap, Bindings::ReflectionMap, Bindings::ReflectionLookup, Bindings::AmbientOcclusionMap, Bindings::ShadowMap})
    {
        CAPTURE(slot);
        CHECK(Bindings::IsBoundByRenderer(slot));
    }
    for (const std::uint32_t slot : {0U, 8U, 10U, 11U, 16U})
    {
        CAPTURE(slot);
        CHECK_FALSE(Bindings::IsBoundByRenderer(slot));
    }
}
