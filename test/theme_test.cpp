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
}

TEST_CASE("themes have value semantics")
{
    auto customized = light_theme();
    REQUIRE(customized == light_theme());

    customized.accent = 0xff00ff;
    REQUIRE(customized != light_theme());
}
