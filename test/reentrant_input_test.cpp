#include <catch2/catch.hpp>
#include <circle/loader.hpp>
#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
enum class containment_callback
{
    entered,
    exited,
    notification
};
struct input_counts
{
    int top_presses{}, top_cancels{}, underlay_presses{}, underlay_clicks{};
};
auto underlay(scene& view, input_counts& data)
{
    auto value = view.content_item()->add<mouse_area>();
    value->width = value->height = 100;
    value->pressed_changed += [&data] { ++data.underlay_presses; };
    value->clicked += [&data] { ++data.underlay_clicks; };
    return value;
}
bool send(scene& view, pointer_event_type type, float x = 20, float y = 20)
{
    pointer_event event;
    event.type = type;
    event.position = {x, y};
    event.button = type == pointer_event_type::move ? mouse_button::none
                                                    : mouse_button::left;
    event.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                        : mouse_buttons::left;
    view.send_pointer_event(event);
    return event.accepted;
}
} // namespace
TEST_CASE(
    "A press that removes its accepting parent does not reach the underlay",
    "[input][reentrant-press]")
{
    runtime host;
    input_counts data;
    scene view{100, 100};
    auto below = underlay(view, data);
    auto parent = view.content_item()->add<item>();
    parent->width = parent->height = 100;
    auto top = parent->add<mouse_area>();
    top->width = top->height = 100;
    const bool hide = GENERATE(true, false);
    const bool reject = GENERATE(true, false);
    top->pressed_changed +=
        [parent, &data, hide, reject](mouse_event& mouse) mutable {
            ++data.top_presses;
            mouse.accepted = !reject;
            if (hide)
            {
                parent->visible = false;
            }
            else
            {
                parent->enabled = false;
            }
        };
    top->canceled += [&data] { ++data.top_cancels; };
    REQUIRE(send(view, pointer_event_type::press));
    REQUIRE(data.top_presses == 1);
    REQUIRE(data.top_cancels == 1);
    REQUIRE_FALSE(top->pressed);
    REQUIRE(data.underlay_presses == (reject ? 1 : 0));
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_clicks == (reject ? 1 : 0));
    send(view, pointer_event_type::press);
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_clicks == (reject ? 2 : 1));
}
TEST_CASE("A Loader target deleted from pressed still consumes that press",
          "[input][reentrant-press]")
{
    runtime host;
    input_counts data;
    scene view{100, 100};
    auto below = underlay(view, data);
    auto slot = view.content_item()->add<loader>();
    slot->width = slot->height = 100;
    slot->set_component<mouse_area>([slot, &data](mouse_area& top) mutable {
        top.pressed_changed += [slot, &data]() mutable {
            ++data.top_presses;
            slot->active = false;
        };
        top.canceled += [&data] { ++data.top_cancels; };
    });
    REQUIRE(send(view, pointer_event_type::press));
    REQUIRE_FALSE(*slot->item);
    REQUIRE(data.top_presses == 1);
    REQUIRE(data.top_cancels == 0);
    REQUIRE(data.underlay_presses == 0);
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_clicks == 0);
    send(view, pointer_event_type::press);
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_clicks == 1);
}
TEST_CASE("Deleting a Loader target during containment entry is safe",
          "[input][entered-destruction]")
{
    runtime host;
    input_counts data;
    scene view{100, 100};
    auto below = underlay(view, data);
    auto slot = view.content_item()->add<loader>();
    slot->width = slot->height = 100;
    const bool from_notification = GENERATE(true, false);
    slot->set_component<mouse_area>(
        [slot, &data, from_notification](mouse_area& top) mutable {
            top.hover_enabled = true;
            if (from_notification)
            {
                top.contains_mouse.value_changed() +=
                    [slot]() mutable { slot->active = false; };
            }
            else
            {
                top.entered += [slot]() mutable { slot->active = false; };
            }
            top.pressed_changed += [&data] { ++data.top_presses; };
        });
    REQUIRE(send(view, pointer_event_type::press));
    REQUIRE_FALSE(*slot->item);
    REQUIRE(data.top_presses == 0);
    REQUIRE(data.underlay_presses == 1);
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_clicks == 1);
}
TEST_CASE("Deleting a grabbed target from containment callbacks is safe",
          "[input][containment-destruction]")
{
    runtime host;
    input_counts data;
    scene view{200, 100};
    auto below = underlay(view, data);
    auto slot = view.content_item()->add<loader>();
    slot->width = slot->height = 100;
    const auto callback =
        GENERATE(containment_callback::entered, containment_callback::exited,
                 containment_callback::notification);
    slot->set_component<mouse_area>([slot, callback](mouse_area& top) mutable {
        if (callback == containment_callback::entered)
        {
            top.entered += [slot]() mutable {
                if (*slot->item &&
                    static_cast<const mouse_area*>((*slot->item).get())
                        ->pressed)
                {
                    slot->active = false;
                }
            };
        }
        else if (callback == containment_callback::exited)
        {
            top.exited += [slot]() mutable { slot->active = false; };
        }
        else
        {
            top.contains_press.value_changed() += [slot](bool inside) mutable {
                if (!inside)
                {
                    slot->active = false;
                }
            };
        }
    });
    REQUIRE(send(view, pointer_event_type::press));
    send(view, pointer_event_type::move, 150, 20);
    if (callback == containment_callback::entered)
    {
        send(view, pointer_event_type::move, 20, 20);
    }
    REQUIRE_FALSE(*slot->item);
    send(view, pointer_event_type::release);
    REQUIRE(data.underlay_presses == 0);
    REQUIRE(data.underlay_clicks == 0);
}

TEST_CASE("Containment cleanup notifications may remove their target",
          "[input][containment-cleanup]")
{
    enum class cleanup
    {
        release,
        reject,
        cancel,
        hover_disable
    };
    runtime host;
    input_counts data;
    int top_clicks = 0;
    scene view{100, 100};
    auto below = underlay(view, data);
    auto slot = view.content_item()->add<loader>();
    slot->width = slot->height = 100;
    const auto moment = GENERATE(cleanup::release, cleanup::reject,
                                 cleanup::cancel, cleanup::hover_disable);
    slot->set_component<mouse_area>(
        [slot, &data, &top_clicks, moment](mouse_area& top) mutable {
            top.hover_enabled = moment == cleanup::hover_disable;
            top.contains_mouse.value_changed() += [slot](bool inside) mutable {
                if (!inside)
                {
                    slot->active = false;
                }
            };
            top.pressed_changed += [&data, moment](mouse_event& event) {
                ++data.top_presses;
                if (moment == cleanup::reject)
                {
                    event.accepted = false;
                }
            };
            top.clicked += [&top_clicks] { ++top_clicks; };
            top.canceled += [&data] { ++data.top_cancels; };
        });
    if (moment == cleanup::hover_disable)
    {
        send(view, pointer_event_type::move);
        auto loaded = *slot->item;
        static_cast<mouse_area*>(loaded.get())->hover_enabled = false;
    }
    else
    {
        REQUIRE(send(view, pointer_event_type::press));
        if (moment == cleanup::cancel)
        {
            auto loaded = *slot->item;
            loaded->enabled = false;
        }
        send(view, pointer_event_type::release);
    }
    REQUIRE_FALSE(*slot->item);
    REQUIRE(data.top_cancels == 0);
    REQUIRE(top_clicks == (moment == cleanup::release ? 1 : 0));
    REQUIRE(data.underlay_presses == (moment == cleanup::reject ? 1 : 0));
    REQUIRE(data.underlay_clicks == (moment == cleanup::reject ? 1 : 0));
}
