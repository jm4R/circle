#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/drag.hpp>
#include <circle/file_dialog.hpp>
#include <circle/render_target.hpp>
#include <circle/text_input.hpp>
#include <circle/window.hpp>

#include "../src/private/gfx.hpp"
#include "../src/private/window_services.hpp"

#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {

void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}

SDL_Window* find_native_window(std::string_view title)
{
    for (const auto id : circle::gfx::window_ids())
    {
        auto* candidate = SDL_GetWindowFromID(id);
        if (candidate && SDL_GetWindowTitle(candidate) == title)
        {
            return candidate;
        }
    }
    return nullptr;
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

TEST_CASE("Window title follows assignments and bindings")
{
    circle::application application;
    circle::property<std::string> document{"Untitled"};
    circle::window view{100, 100};
    REQUIRE(view.title->empty());

    view.title = "Circle title test";
    auto* native = find_native_window(*view.title);
    REQUIRE(native != nullptr);

    view.title = BIND_EQ(document);
    REQUIRE(std::string_view{SDL_GetWindowTitle(native)} == "Untitled");
    document = "Report";
    REQUIRE(std::string_view{SDL_GetWindowTitle(native)} == "Report");
    view.title = "";
    REQUIRE(std::string_view{SDL_GetWindowTitle(native)}.empty());
    document = "Ignored";
    REQUIRE(view.title->empty());
    REQUIRE(std::string_view{SDL_GetWindowTitle(native)}.empty());
}

TEST_CASE("Window visibility follows requests and native SDL events")
{
    using circle::window_visibility;
    struct test_window : circle::window
    {
        using window::handle_sdl_event;
    };

    circle::application application;
    circle::property<window_visibility> requested{window_visibility::hidden};
    test_window view;
    view.title = "Circle visibility test";
    auto* native = find_native_window(*view.title);
    REQUIRE(native != nullptr);
    REQUIRE(*view.visibility == window_visibility::hidden);

    view.visibility = BIND_EQ(requested);
    requested = window_visibility::automatic_visibility;
    REQUIRE(*view.visibility == window_visibility::windowed);

    const auto dispatch = [&] {
        SDL_SyncWindow(native);
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            view.handle_sdl_event(event);
        }
    };

    REQUIRE(SDL_HideWindow(native));
    dispatch();
    REQUIRE(*view.visibility == window_visibility::hidden);
    requested = window_visibility::windowed;
    REQUIRE(*view.visibility == window_visibility::windowed);

    if (std::string_view{SDL_GetCurrentVideoDriver()} == "windows")
    {
        requested = window_visibility::minimized;
        dispatch();
        REQUIRE(*view.visibility == window_visibility::minimized);
        view.show_normal();
        dispatch();
        REQUIRE(*view.visibility == window_visibility::windowed);

        view.show_maximized();
        dispatch();
        REQUIRE(*view.visibility == window_visibility::maximized);
        REQUIRE(SDL_RestoreWindow(native));
        dispatch();
        REQUIRE(*view.visibility == window_visibility::windowed);

        view.show_full_screen();
        dispatch();
        REQUIRE(*view.visibility == window_visibility::full_screen);
        view.show_normal();
        dispatch();
        REQUIRE(*view.visibility == window_visibility::windowed);
    }

    view.hide();
    REQUIRE(*view.visibility == window_visibility::hidden);
    view.show();
    REQUIRE(*view.visibility == window_visibility::windowed);
}

TEST_CASE("Window flags configure creation and report native changes")
{
    using circle::window_flags;
    constexpr auto initial = window_flags::frameless_window_hint |
                             window_flags::window_stays_on_top_hint |
                             window_flags::window_does_not_accept_focus |
                             window_flags::fixed_size;
    circle::application application;
    circle::property<window_flags> requested{initial};
    circle::window view{100, 100, initial};
    REQUIRE(*view.flags == initial);

    view.flags = BIND_EQ(requested);
    requested = initial & ~window_flags::frameless_window_hint;
    const auto* driver = std::getenv("SDL_VIDEODRIVER");
    if (driver && std::string(driver) == "dummy")
    {
        REQUIRE(*view.flags == initial);
    }
    else
    {
        REQUIRE(*view.flags == *requested);
    }

    requested = initial;
    REQUIRE(*view.flags == initial);
    REQUIRE(view.snapshot());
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
    circle::window window{100, 100, circle::window_flags::frameless_window_hint};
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

TEST_CASE("Window minimum size grows a smaller window and rejects negatives")
{
    circle::application application;
    circle::window view{300, 200};
    view.title = "Circle minimum size test";
    REQUIRE(*view.minimum_width == 0);
    REQUIRE(*view.minimum_height == 0);

    view.minimum_width = 500;
    view.minimum_height = 250;
    REQUIRE(*view.width == Approx(500));
    REQUIRE(*view.height == Approx(250));
    int native_width{}, native_height{};
    SDL_GetWindowMinimumSize(find_native_window("Circle minimum size test"),
                             &native_width, &native_height);
    REQUIRE(native_width == 500);
    REQUIRE(native_height == 250);

    view.minimum_width = 400;
    REQUIRE(*view.width == Approx(500));

    view.minimum_width = -5;
    REQUIRE(*view.minimum_width == 0);
}

TEST_CASE("A window provides the services of SDL and lets replace one",
          "[window][services]")
{
    using namespace circle;

    application app;
    window view{100, 80};
    REQUIRE(view.platform_services().set_cursor);
    REQUIRE(view.platform_services().start_text_input);
    REQUIRE(view.platform_services().show_file_dialog);
    REQUIRE_FALSE(view.platform_services().start_drag);
    REQUIRE_FALSE(view.has_asynchronous_clipboard());

    view.set_clipboard_text("from circle");
    REQUIRE(view.clipboard_text() == "from circle");

    auto services = view.platform_services();
    int drags = 0;
    services.start_drag = [&](const platform_drag_request&) {
        ++drags;
        return std::optional{drop_action::copy};
    };
    view.set_platform_services(std::move(services));
    auto source = view.content_item()->add<item>();
    auto& dragging = source->attached<drag>();
    dragging.drag_type = drag::automatic;
    dragging.active = true;
    REQUIRE(drags == 1);
    REQUIRE(view.clipboard_text() == "from circle");

    auto editor = view.content_item()->add<text_input>();
    editor->force_active_focus();
}
