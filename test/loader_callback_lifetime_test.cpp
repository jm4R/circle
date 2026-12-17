#include <catch2/catch.hpp>
#include <circle/controls/button.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
void unload_from_loader_callback(int mode)
{
    runtime host;
    scene view{500, 300};
    int fires = 0, loads = 0, clicks = 0;
    bool armed = false;
    tracking_ptr<loader> inner;
    auto outer = view.content_item()->add<loader>();
    outer->width = 300;
    outer->height = 110;
    auto fire = [&, outer](int cause) mutable {
        if (armed && mode == cause)
        {
            armed = false;
            ++fires;
            outer->active = false;
        }
    };
    outer->set_component<loader>([&](loader& child) {
        inner = object::tracking_from(&child);
        child.active = false;
        child.implicit_width.value_changed() += [fire](unit value) mutable {
            if (value > 0)
            {
                fire(0);
            }
        };
        child.item.value_changed() += [fire](item_ptr value) mutable {
            if (value)
            {
                fire(1);
            }
        };
        child.progress.value_changed() += [fire](float value) mutable {
            if (value == 1)
            {
                fire(2);
            }
        };
        child.status.value_changed() += [fire](loader::status_t value) mutable {
            if (value == loader::ready)
            {
                fire(3);
            }
        };
        child.loaded += [&] { ++loads; };
    });
    auto heartbeat = view.content_item()->add<button>();
    heartbeat->x = 320;
    heartbeat->y = 150;
    heartbeat->width = 150;
    heartbeat->height = 60;
    heartbeat->clicked += [&] { ++clicks; };
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        armed = true;
        outer->active = true;
        REQUIRE(inner);
        inner->active = true;
        inner->set_component<rectangle>([](rectangle& tile) {
            tile.implicit_width = 160;
            tile.implicit_height = 70;
        });
        CHECK_FALSE(inner);
        CHECK_FALSE(*outer->item);
        CHECK(outer->status == loader::null);
        CHECK(fires == iteration + 1);
        CHECK(loads == 0);
        pointer_event event;
        event.type = pointer_event_type::press;
        event.position = {375, 180};
        event.button = mouse_button::left;
        event.buttons = mouse_buttons::left;
        view.send_pointer_event(event);
        event.type = pointer_event_type::release;
        event.buttons = mouse_buttons::none;
        view.send_pointer_event(event);
        CHECK(clicks == iteration + 1);
    }
}
} // namespace
TEST_CASE("A Loader may be destroyed from its implicit width observer",
          "[loader][loader-callback-lifetime]")
{
    unload_from_loader_callback(0);
}
TEST_CASE("A Loader may be destroyed from its item observer",
          "[loader][loader-callback-lifetime]")
{
    unload_from_loader_callback(1);
}
TEST_CASE("A Loader may be destroyed from its progress observer",
          "[loader][loader-callback-lifetime]")
{
    unload_from_loader_callback(2);
}
TEST_CASE("A Loader may be destroyed from its ready status observer",
          "[loader][loader-callback-lifetime]")
{
    unload_from_loader_callback(3);
}

TEST_CASE("A Loader source replacement from progress retains the new factory",
          "[loader][loader-callback-lifetime]")
{
    auto value = make_ptr<loader>();
    bool replaced = false;
    value->progress.value_changed() += [&](float progress) {
        if (progress == 1 && !replaced)
        {
            replaced = true;
            value->set_component<rectangle>(
                [](rectangle& child) { child.width = 140; });
        }
    };
    value->set_component<rectangle>([](rectangle& child) { child.width = 80; });
    value->ensure_polished();
    REQUIRE(*value->item);
    CHECK(value->status == loader::ready);
    CHECK((*value->item)->width == Approx(140));
    value->active = false;
    value->active = true;
    REQUIRE(*value->item);
    CHECK((*value->item)->width == Approx(140));
}

TEST_CASE("A Loader source replacement from item retains the new factory",
          "[loader][loader-callback-lifetime]")
{
    auto value = make_ptr<loader>();
    bool replaced = false;
    value->item.value_changed() += [&](item_ptr child) {
        if (child && !replaced)
        {
            replaced = true;
            value->set_component<rectangle>(
                [](rectangle& next) { next.width = 140; });
        }
    };
    value->set_component<rectangle>([](rectangle& child) { child.width = 80; });
    value->ensure_polished();
    REQUIRE(*value->item);
    CHECK(value->status == loader::ready);
    CHECK((*value->item)->width == Approx(140));
    value->active = false;
    value->active = true;
    REQUIRE(*value->item);
    CHECK((*value->item)->width == Approx(140));
}
