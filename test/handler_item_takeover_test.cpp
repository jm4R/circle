#include <catch2/catch.hpp>
#include <circle/controls/button.hpp>
#include <circle/drag_handler.hpp>
#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <functional>
using namespace circle;
namespace {
struct counts
{
    int presses{}, releases{}, clicks{}, cancels{};
};
void pointer(scene& view, pointer_event_type type, float x)
{
    pointer_event e;
    e.type = type;
    e.position = {x, 101};
    e.button = mouse_button::left;
    e.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                    : mouse_buttons::left;
    view.send_pointer_event(e);
}
} // namespace
TEST_CASE("An item click is canceled only when a handler may take it over",
          "[input][handler-item-takeover]")
{
    runtime host;
    counts events;
    scene view{500, 300};
    tracking_ptr<item> target;
    std::function<bool()> pressed;
    const bool use_button = GENERATE(false, true);
    const bool allowed = GENERATE(false, true);
    if (use_button)
    {
        auto widget = view.content_item()->add<button>();
        target = widget;
        pressed = [widget] { return *widget->pressed; };
        widget->pressed.value_changed() += [&](bool value) {
            if (value)
            {
                ++events.presses;
            }
        };
        widget->released += [&] { ++events.releases; };
        widget->clicked += [&] { ++events.clicks; };
        widget->canceled += [&] { ++events.cancels; };
    }
    else
    {
        auto widget = view.content_item()->add<mouse_area>();
        target = widget;
        pressed = [widget] { return *widget->pressed; };
        widget->pressed_changed += [&] { ++events.presses; };
        widget->released += [&] { ++events.releases; };
        widget->clicked += [&] { ++events.clicks; };
        widget->canceled += [&] { ++events.cancels; };
    }
    target->x = 40;
    target->y = 56;
    target->width = 240;
    target->height = 90;
    auto drag = target->add<drag_handler>();
    drag->y_axis.enabled = false;
    if (!allowed)
    {
        drag->grab_permissions =
            *drag->grab_permissions &
            ~std::uint32_t(pointer_handler::can_take_over_from_items);
    }
    pointer(view, pointer_event_type::press, 160);
    REQUIRE(pressed());
    REQUIRE(events.presses == 1);
    pointer(view, pointer_event_type::move, 190);
    CHECK(*drag->active == allowed);
    CHECK(pressed() == !allowed);
    CHECK(events.cancels == (allowed ? 1 : 0));
    CHECK(*target->x == (allowed ? 70 : 40));
    pointer(view, pointer_event_type::move, 220);
    pointer(view, pointer_event_type::release, 220);
    CHECK_FALSE(pressed());
    CHECK_FALSE(drag->active);
    CHECK(events.clicks == (allowed ? 0 : 1));
    CHECK(events.releases == (allowed ? 0 : 1));
    const float center = *target->x + 120;
    pointer(view, pointer_event_type::press, center);
    pointer(view, pointer_event_type::release, center);
    CHECK(events.presses == 2);
    CHECK(events.clicks == (allowed ? 1 : 2));
    CHECK(events.releases == (allowed ? 1 : 2));
    CHECK(events.cancels == (allowed ? 1 : 0));
}
TEST_CASE(
    "Canceling the scene from an item's stolen-grab signal revokes takeover",
    "[input][handler-item-takeover]")
{
    runtime host;
    bool canceled = false;
    scene view{500, 300};
    auto target = view.content_item()->add<mouse_area>();
    target->x = 40;
    target->y = 56;
    target->width = 240;
    target->height = 90;
    auto drag = target->add<drag_handler>();
    target->canceled += [&] {
        canceled = true;
        view.cancel_pointer_sequence();
    };
    pointer(view, pointer_event_type::press, 160);
    pointer(view, pointer_event_type::move, 190);
    CHECK(canceled);
    CHECK_FALSE(target->pressed);
    CHECK_FALSE(drag->active);
    CHECK(*target->x == 40);
}
