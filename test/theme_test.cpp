#include <circle/theme.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("built-in themes provide distinct semantic palettes")
{
    const auto light = light_theme();
    const auto dark = dark_theme();

    REQUIRE(light != dark);
    REQUIRE(light.window_background != dark.window_background);
    REQUIRE(light.foreground != dark.foreground);
    REQUIRE(light.control_height > 0);
    REQUIRE(dark.control_height == light.control_height);
    REQUIRE(light.animations_enabled);
    REQUIRE(dark.animations_enabled);
    REQUIRE(light.short_animation_duration > 0);
    REQUIRE(light.medium_animation_duration >=
            light.short_animation_duration);
    REQUIRE(light.progress_animation_duration >
            light.medium_animation_duration);
}

TEST_CASE("themes have value semantics")
{
    auto customized = light_theme();
    REQUIRE(customized == light_theme());

    customized.accent = 0xff00ff;
    REQUIRE(customized != light_theme());

    customized = light_theme();
    customized.animations_enabled = false;
    REQUIRE(customized != light_theme());
}
