#include <catch2/catch.hpp>

#include "embedded_view_test_access.hpp"
#include <circle/embedded_view.hpp>
#include <circle/mouse_area.hpp>
#include <circle/number_animation.hpp>
#include <circle/rectangle.hpp>
#include <circle/text_edit.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <thread>

using namespace circle;
using namespace std::chrono_literals;

namespace {
class embedded_input_probe : public item
{
public:
    int pointer_events{};
    int wheel_events{};
    int key_events{};
    int text_events{};
    int input_method_events{};
    bool accept{true};
    event last_event;

    embedded_input_probe()
    {
        key_pressed += [this](key_event& value) {
            ++key_events;
            value.accepted = accept;
        };
    }

    bool is_mouse_target() const override { return true; }

protected:
    void on_event(event& value) override
    {
        last_event = value;
        switch (value.type)
        {
        case event_type::pointer:
            ++pointer_events;
            value.pointer.accepted = accept;
            break;
        case event_type::wheel:
            ++wheel_events;
            value.wheel.accepted = accept;
            break;
        case event_type::key:
            ++key_events;
            value.key.accepted = accept;
            break;
        case event_type::text_input:
            ++text_events;
            value.text_input.accepted = accept;
            break;
        case event_type::input_method:
            ++input_method_events;
            value.input_method.accepted = accept;
            break;
        default:
            break;
        }
    }
};
} // namespace

TEST_CASE("Embedded view composes runtime scene input and raster rendering",
          "[embedded-view]")
{
    embedded_view view;
    view.set_size(64, 48, 2);
    embedded_view_test_access::use_raster(view, 128, 96, 2);

    auto background = view.make_content<rectangle>();
    background->width = 64;
    background->height = 48;
    background->color = red;
    auto input = background->add<mouse_area>();
    input->width = 64;
    input->height = 48;

    pointer_event press;
    press.type = pointer_event_type::press;
    press.id = 1;
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    press.position = {20, 10};
    REQUIRE(view.handle_event(press));
    REQUIRE(press.accepted);
    REQUIRE(input->pressed);

    view.update(16ms);
    REQUIRE(view.render({render_background::transparent}) ==
            render_result::rendered);
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(view.render({render_background::transparent}) ==
            render_result::rendered);
}

TEST_CASE("Embedded views advance independent runtimes", "[embedded-view]")
{
    embedded_view first;
    embedded_view second;
    property<unit> first_value{0};
    property<unit> second_value{0};
    auto first_animation =
        first.invoke([&] { return make_ptr<number_animation>(first_value); });
    auto second_animation =
        second.invoke([&] { return make_ptr<number_animation>(second_value); });
    first_animation->to = 10;
    second_animation->to = 20;
    first_animation->duration = 100;
    second_animation->duration = 100;
    first_animation->start();
    second_animation->start();

    first.update(50ms);
    second.update(25ms);
    REQUIRE(*first_value == Approx(5));
    REQUIRE(*second_value == Approx(5));
}

TEST_CASE("Embedded view forwards neutral input and acceptance",
          "[embedded-view][input]")
{
    embedded_view view;
    view.set_size(80, 40);
    auto probe = view.make_content<embedded_input_probe>();
    probe->width = 80;
    probe->height = 40;
    probe->focus = true;

    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.id = 1;
    pointer.position = {10, 10};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    REQUIRE(view.handle_event(pointer));
    view.cancel_pointer_sequence();
    pointer.id = 2;
    REQUIRE(view.handle_event(pointer));
    view.cancel_pointer_sequence();

    wheel_event wheel;
    wheel.position = {10, 10};
    wheel.pixel_delta = {0, 4};
    REQUIRE(view.handle_event(wheel));
    key_event key;
    key.type = key_event_type::press;
    key.key = key_code::a;
    REQUIRE(view.handle_event(key));
    text_input_event text{"owned text"};
    REQUIRE(view.handle_event(text));
    input_method_event input_method{"composition", 1, 2};
    REQUIRE(view.handle_event(input_method));
    REQUIRE(probe->pointer_events == 2);
    REQUIRE(probe->wheel_events == 1);
    REQUIRE(probe->key_events == 1);
    REQUIRE(probe->text_events == 1);
    REQUIRE(probe->input_method_events == 1);
}

TEST_CASE("Embedded posted events are owned bounded and view-local",
          "[embedded-view][input]")
{
    embedded_view view{{embedded_gl_state_policy::preserve, 2}};
    view.set_size(80, 40);
    auto probe = view.make_content<embedded_input_probe>();
    probe->width = 80;
    probe->height = 40;
    probe->focus = true;

    event first;
    first.type = event_type::text_input;
    first.text_input.text = "first";
    event second = first;
    second.text_input.text = "second";
    REQUIRE(view.post_event(first));
    first.text_input.text = "mutated after posting";
    bool posted_from_thread{};
    std::thread producer([&] { posted_from_thread = view.post_event(second); });
    producer.join();
    REQUIRE(posted_from_thread);
    REQUIRE_FALSE(view.post_event(second));
    event unsafe;
    unsafe.type = event_type::user;
    REQUIRE_FALSE(view.post_event(unsafe));
    REQUIRE(probe->text_events == 0);
    view.update(std::chrono::nanoseconds{});
    REQUIRE(probe->text_events == 2);
    REQUIRE(probe->last_event.text_input.text == "second");

    auto discarded = std::make_unique<embedded_view>();
    REQUIRE(discarded->post_event(first));
    discarded.reset();
    embedded_view other;
    other.set_size(80, 40);
    auto other_probe = other.make_content<embedded_input_probe>();
    other_probe->width = 80;
    other_probe->height = 40;
    other_probe->focus = true;
    REQUIRE(other.post_event(second));
    other.update(std::chrono::nanoseconds{});
    REQUIRE(other_probe->text_events == 1);
    REQUIRE(probe->text_events == 2);
    REQUIRE(probe->text_events == 2);
}

TEST_CASE("Embedded services bridge cursor clipboard and IME",
          "[embedded-view][input][services]")
{
    embedded_view view;
    view.set_size(120, 40);
    embedded_view_test_access::use_raster(view, 120, 40);
    std::string cursor;
    std::string clipboard;
    bool text_input_active{};
    int area_updates{};
    view.set_platform_services({
        [&](std::string_view value) { cursor = value; },
        [&](bool value) { text_input_active = value; },
        [&](rect) { ++area_updates; },
        [&] { return clipboard; },
        [&](std::string_view value) { clipboard = value; },
    });
    auto editor = view.make_content<text_edit>();
    editor->width = 120;
    editor->height = 40;
    editor->cursor = "text";
    editor->text = "copy me";
    editor->focus = true;
    editor->select_all();
    REQUIRE(text_input_active);

    pointer_event move;
    move.type = pointer_event_type::move;
    move.position = {5, 5};
    view.handle_event(move);
    REQUIRE(cursor == "text");
    REQUIRE(view.render() == render_result::rendered);
    REQUIRE(area_updates == 1);

    key_event copy;
    copy.type = key_event_type::press;
    copy.key = key_code::c;
    copy.modifiers = key_modifiers::control;
    REQUIRE(view.handle_event(copy));
    REQUIRE(clipboard == "copy me");
    view.set_platform_services({});
}

TEST_CASE("Embedded view destruction restores only surviving runtimes",
          "[embedded-view][runtime][lifetime]")
{
    REQUIRE(runtime::current() == nullptr);
    {
        embedded_view view;
        auto content = view.make_content<rectangle>();
        REQUIRE(runtime::current() != nullptr);
    }
    REQUIRE(runtime::current() == nullptr);

    auto first = std::make_unique<embedded_view>();
    auto second = std::make_unique<embedded_view>();
    auto* second_runtime = second->invoke([] { return runtime::current(); });
    first.reset();
    REQUIRE(runtime::current() == second_runtime);
    auto content = second->make_content<rectangle>();
    REQUIRE(content);
    content.reset();
    second.reset();
    REQUIRE(runtime::current() == nullptr);

    runtime host;
    {
        embedded_view view;
        auto content = view.make_content<rectangle>();
    }
    REQUIRE(runtime::current() == &host);
}
