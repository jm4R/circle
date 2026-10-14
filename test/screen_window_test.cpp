#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/render_target.hpp>
#include <circle/window.hpp>

#include "../src/private/window_services.hpp"

#include <cstdlib>
#include <stdexcept>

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

TEST_CASE("System move hit test preserves logical coordinates and normal input")
{
    const std::function<bool(circle::point)> title_bar = [](circle::point p) {
        return p.x >= 0 && p.x < 160 && p.y >= 0 && p.y < 32;
    };
    using circle::detail::system_move_hit_test;
    REQUIRE(system_move_hit_test(title_bar, {12, 20}) == SDL_HITTEST_DRAGGABLE);
    REQUIRE(system_move_hit_test(title_bar, {160, 20}) == SDL_HITTEST_NORMAL);
    REQUIRE(system_move_hit_test(title_bar, {12, 32}) == SDL_HITTEST_NORMAL);
    REQUIRE(system_move_hit_test(title_bar, {-1, 20}) == SDL_HITTEST_NORMAL);
    REQUIRE(system_move_hit_test({}, {12, 20}) == SDL_HITTEST_NORMAL);
    REQUIRE(system_move_hit_test(
                [](circle::point) -> bool {
                    throw std::runtime_error("hit test failed");
                },
                {12, 20}) == SDL_HITTEST_NORMAL);
}

TEST_CASE("Window registers and removes a native system move hit test")
{
    circle::application application;
    circle::window window{100, 100, true};
    const auto installed = window.set_system_move_hit_test(
        [](circle::point p) { return p.y < 30; });
    const auto* driver = std::getenv("SDL_VIDEODRIVER");
    if (driver && std::string(driver) == "dummy")
    {
        REQUIRE_FALSE(installed);
        REQUIRE_FALSE(window.set_system_move_hit_test({}));
    }
    else
    {
        REQUIRE(installed);
        REQUIRE(window.set_system_move_hit_test(
            [](circle::point p) { return p.y < 20; }));
        REQUIRE(window.set_system_move_hit_test({}));
    }
    REQUIRE(window.snapshot());
}
