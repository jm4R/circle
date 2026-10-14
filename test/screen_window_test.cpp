#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/render_target.hpp>
#include <circle/window.hpp>

namespace {

void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}

TEST_CASE("Window snapshot preserves pending presentation state")
{
    using namespace circle;

    application application;
    window view{80, 60};
    raster_target presentation{80, 60};
    int frames{};
    view.frame_rendered.connect([&] { ++frames; });

    REQUIRE(view.update_pending());
    REQUIRE(view.snapshot());
    REQUIRE(view.update_pending());
    REQUIRE(frames == 0);

    const auto dense = view.snapshot(2.0f, {render_background::transparent});
    REQUIRE(dense.width() == 160);
    REQUIRE(dense.height() == 120);
    REQUIRE(view.update_pending());
    REQUIRE(frames == 0);

    REQUIRE(view.render_if_needed(presentation) == render_result::rendered);
    REQUIRE(frames == 1);
}

} // namespace

TEST_CASE("Screen publishes usable geometry and density metrics")
{
    using namespace circle;

    application application;
    window window{320, 200};
    const auto& value = window.screen;

    require(*value.width > 0 && *value.height > 0,
            "Screen did not publish display dimensions");
    require(*value.desktop_available_width > 0 &&
                *value.desktop_available_height > 0,
            "Screen did not publish available desktop dimensions");
    require(*value.virtual_width >= *value.width &&
                *value.virtual_height >= *value.height,
            "Virtual desktop does not contain the current screen");
    require(*value.device_pixel_ratio > 0.0f &&
                *value.logical_pixel_density > 0.0f &&
                *value.pixel_density > 0.0f,
            "Screen did not publish usable density metrics");
}
#include <cstdlib>

TEST_CASE("Window system move reports unsupported dummy hosts")
{
    circle::application application;
    circle::window window{100, 100};
    const auto* driver = std::getenv("SDL_VIDEODRIVER");
    if (driver && std::string(driver) == "dummy")
    {
        REQUIRE_FALSE(window.start_system_move());
    }
}

TEST_CASE("Window supports borderless creation and decoration changes")
{
    circle::application application;
    circle::window decorated{100, 100};
    circle::window frameless{100, 100, true};

    REQUIRE_FALSE(decorated.borderless());
    REQUIRE(frameless.borderless());
    const auto* driver = std::getenv("SDL_VIDEODRIVER");
    if (driver && std::string(driver) == "dummy")
    {
        REQUIRE_FALSE(frameless.set_borderless(false));
        REQUIRE(frameless.borderless());
        REQUIRE_FALSE(decorated.set_borderless(true));
        REQUIRE_FALSE(decorated.borderless());
    }
    else
    {
        REQUIRE(frameless.set_borderless(false));
        REQUIRE_FALSE(frameless.borderless());
        REQUIRE(decorated.set_borderless(true));
        REQUIRE(decorated.borderless());
    }
    REQUIRE(frameless.set_borderless(frameless.borderless()));
    REQUIRE(decorated.set_borderless(decorated.borderless()));
    REQUIRE(decorated.snapshot());
}
