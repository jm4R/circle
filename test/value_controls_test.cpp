#include <circle/controls/progress_bar.hpp>
#include <circle/controls/slider.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

class driven_slider : public slider
{
public:
    void press(float x, float y)
    {
        send_pointer(pointer_event_type::press, x, y);
    }

    void move(float x, float y)
    {
        send_pointer(pointer_event_type::move, x, y);
    }

    void release(float x, float y)
    {
        send_pointer(pointer_event_type::release, x, y);
    }

    void key(key_code code)
    {
        key_event ev{code};
        key_pressed(ev);
    }

private:
    void send_pointer(pointer_event_type type, float x, float y)
    {
        event ev;
        ev.type = event_type::pointer;
        ev.pointer.type = type;
        ev.pointer.position = {x, y};
        ev.pointer.button = mouse_button::left;
        ev.pointer.buttons = type == pointer_event_type::release
                                 ? mouse_buttons::none
                                 : mouse_buttons::left;
        on_event(ev);
    }
};

} // namespace

TEST_CASE("progress bar clamps and normalizes its value")
{
    trackable<progress_bar> bar;
    bar->from = 10;
    bar->to = 20;
    bar->value = 15;
    REQUIRE(*bar->position == Approx(0.5f));
    REQUIRE(*bar->visual_position == Approx(0.5f));
    REQUIRE_FALSE(*bar->indeterminate);

    bar->value = 30;
    REQUIRE(bar->value == 20.0f);
    REQUIRE(*bar->position == Approx(1.0f));
}

TEST_CASE("progress bar supports reversed and degenerate ranges")
{
    trackable<progress_bar> bar;
    bar->from = 100;
    bar->to = 0;
    bar->value = 25;
    REQUIRE(*bar->position == Approx(0.75f));

    bar->to = 100;
    REQUIRE(*bar->position == Approx(0.0f));

    int position_changes = 0;
    bar->position.value_changed().connect([&] { ++position_changes; });
    bar->from = 0;
    REQUIRE(*bar->position == Approx(1.0f));
    REQUIRE(position_changes == 1);

    bar->indeterminate = true;
    REQUIRE(*bar->indeterminate);
}

TEST_CASE("slider click and drag update a stepped value")
{
    trackable<driven_slider> slider;
    slider->width = 118;
    slider->height = 18;
    slider->from = 0;
    slider->to = 100;
    slider->step_size = 10;
    slider->snap_mode = slider::snap_always;
    int moves = 0;
    slider->moved += [&] { ++moves; };

    slider->press(59, 9);
    REQUIRE(slider->value == 50.0f);
    slider->move(109, 9);
    REQUIRE(slider->value == 100.0f);
    slider->release(109, 9);
    REQUIRE(moves == 2);
}

TEST_CASE("Slider separates snapping, handle motion and value publication")
{
    trackable<driven_slider> control;
    control->width = 118;
    control->height = 18;
    control->to = 100;
    control->step_size = 10;
    REQUIRE(control->live);
    REQUIRE(control->snap_mode == slider::no_snap);
    control->press(52, 9);
    REQUIRE(*control->value == Approx(43));
    control->release(52, 9);
    control->snap_mode = slider::snap_on_release;
    control->live = false;
    control->press(52, 9);
    control->move(66, 9);
    REQUIRE(*control->position == Approx(0.57));
    REQUIRE(*control->value == Approx(43));
    control->release(66, 9);
    REQUIRE(*control->position == Approx(0.6));
    REQUIRE(*control->value == Approx(60));
    control->snap_mode = slider::snap_always;
    control->press(52, 9);
    REQUIRE(*control->position == Approx(0.4));
    REQUIRE(*control->value == Approx(60));
    control->release(52, 9);
    REQUIRE(*control->value == Approx(40));
}

TEST_CASE("vertical slider increases toward the top")
{
    trackable<driven_slider> slider;
    slider->orientation = orientation::vertical;
    slider->width = 18;
    slider->height = 118;
    slider->from = 0;
    slider->to = 1;

    slider->press(9, 9);
    REQUIRE(slider->value == Approx(1.0f));
    slider->move(9, 109);
    REQUIRE(slider->value == Approx(0.0f));
}

TEST_CASE("Slider defers a touch press and tracks motion along its own axis")
{
    runtime host_runtime;
    scene host{220, 220};
    auto control = host.content_item()->add<slider>();
    control->width = 120;
    control->height = 120;
    control->to = 100;
    control->value = 30;
    control->step_size = 10;
    control->snap_mode = slider::snap_always;
    const auto send = [&](pointer_event_type type, point position) {
        pointer_event event{};
        event.type = type;
        event.device = pointer_device_type::touch;
        event.position = position;
        event.button = mouse_button::left;
        event.buttons = type == pointer_event_type::release
                            ? mouse_buttons::none
                            : mouse_buttons::left;
        host.send_pointer_event(event);
    };

    SECTION("A tap applies on release")
    {
        send(pointer_event_type::press, {110, 40});
        REQUIRE(control->pressed);
        REQUIRE(*control->value == 30);
        send(pointer_event_type::release, {110, 40});
        REQUIRE(*control->value == 100);
        REQUIRE_FALSE(control->pressed);
    }

    SECTION("Horizontal movement starts the drag")
    {
        send(pointer_event_type::press, {60, 20});
        send(pointer_event_type::move, {65, 80});
        REQUIRE(*control->value == 30);
        send(pointer_event_type::move, {95, 80});
        REQUIRE(*control->value == 80);
        send(pointer_event_type::release, {110, 80});
        REQUIRE(*control->value == 100);
    }

    SECTION("Cross-axis motion does not start a vertical drag")
    {
        control->orientation = orientation::vertical;
        send(pointer_event_type::press, {20, 60});
        send(pointer_event_type::move, {80, 55});
        REQUIRE(*control->value == 30);
        host.cancel_pointer_sequence();
        REQUIRE_FALSE(control->pressed);
        REQUIRE(*control->value == 30);
    }
}

TEST_CASE("slider keyboard interaction steps like QQuickSlider")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_slider = make_ptr<driven_slider>();
    auto& slider = *owned_slider;
    slider.from = 10;
    slider.to = 0;
    slider.value = 6;
    slider.step_size = 2;
    host.content_item()->add(owned_slider);
    slider.focus = true;

    // Like QQuickSlider: value += stepSize regardless of the range direction.
    slider.key(key_code::right);
    REQUIRE(slider.value == 8.0f);
    slider.key(key_code::left);
    slider.key(key_code::left);
    REQUIRE(slider.value == 4.0f);
    slider.key(key_code::end);
    slider.key(key_code::home);
    slider.key(key_code::up);
    REQUIRE(slider.value == 4.0f);

    slider.from = 0;
    slider.to = 1000;
    slider.value = 500;
    slider.step_size = 0;
    slider.key(key_code::right);
    REQUIRE(slider.value == Approx(500.1f));

    slider.orientation = circle::orientation::vertical;
    slider.step_size = 1;
    slider.value = 5;
    slider.key(key_code::up);
    slider.key(key_code::right);
    REQUIRE(slider.value == 6.0f);
    slider.key(key_code::down);
    slider.key(key_code::down);
    REQUIRE(slider.value == 4.0f);
}

TEST_CASE("slider keyboard presses and pointer drags track separate state")
{
    runtime host_runtime;
    scene host{240, 100};
    auto control = host.content_item()->add<slider>();
    control->width = 200;
    control->height = 40;
    control->step_size = 1;
    control->force_active_focus();

    int moves = 0;
    control->moved += [&] { ++moves; };
    const auto key = [&](key_event_type type, key_code code) {
        key_event event{code};
        event.type = type;
        host.send_key_event(event);
    };
    const auto pointer = [&](pointer_event_type type, unit x,
                             mouse_button button, mouse_buttons buttons) {
        pointer_event event{};
        event.type = type;
        event.position = {x, 20};
        event.button = button;
        event.buttons = buttons;
        host.send_pointer_event(event);
    };

    key(key_event_type::press, key_code::up);
    REQUIRE_FALSE(control->pressed);
    key(key_event_type::press, key_code::right);
    REQUIRE(control->pressed);
    REQUIRE(*control->value == 1);
    pointer(pointer_event_type::move, 0, mouse_button::none,
            mouse_buttons::none);
    REQUIRE(*control->value == 1);
    key(key_event_type::release, key_code::right);
    REQUIRE_FALSE(control->pressed);
    key(key_event_type::press, key_code::right);
    REQUIRE(control->pressed);
    REQUIRE(moves == 1);
    key(key_event_type::release, key_code::right);

    pointer(pointer_event_type::press, 199, mouse_button::left,
            mouse_buttons::left);
    REQUIRE(control->pressed);
    key(key_event_type::release, key_code::x);
    REQUIRE_FALSE(control->pressed);
    pointer(pointer_event_type::move, 0, mouse_button::none,
            mouse_buttons::left);
    REQUIRE(*control->value == 0);
    host.cancel_pointer_sequence();
    pointer(pointer_event_type::move, 199, mouse_button::none,
            mouse_buttons::none);
    REQUIRE(*control->value == 0);
}

TEST_CASE("slider orientation changes its implicit dimensions")
{
    trackable<slider> control;
    REQUIRE(control->implicit_width == 160.0f);
    REQUIRE(control->implicit_height == light_theme().slider_thumb_size);

    control->orientation = orientation::vertical;
    REQUIRE(control->implicit_width == light_theme().slider_thumb_size);
    REQUIRE(control->implicit_height == 160.0f);
}

TEST_CASE("slider exposes bindable position and visual position")
{
    trackable<slider> value;
    value->from = 0;
    value->to = 200;
    property<unit> mirrored;
    mirrored = BIND((value->position, p), p * 10);
    value->value = 50;
    REQUIRE(*value->position == Approx(0.25f));
    REQUIRE(*value->visual_position == Approx(0.25f));
    REQUIRE(*mirrored == Approx(2.5f));

    value->orientation = orientation::vertical;
    REQUIRE(*value->visual_position == Approx(0.75f));

    value->from = 5;
    value->to = 5;
    REQUIRE(*value->position == 0);
}

TEST_CASE("slider ignores the wheel unless wheel_enabled like Qt")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_slider = make_ptr<slider>();
    auto& value = *owned_slider;
    value.width = 200;
    value.value = 0.5f;
    host.content_item()->add(owned_slider);
    int moves = 0;
    value.moved += [&] { ++moves; };

    event wheel{};
    wheel.type = event_type::wheel;
    wheel.wheel.position = {100, 10};
    wheel.wheel.angle_delta = {0, -1};
    host.send_event(wheel);
    REQUIRE(value.value == 0.5f);
    REQUIRE_FALSE(wheel.wheel.accepted);

    value.wheel_enabled = true;
    wheel.wheel.accepted = false;
    host.send_event(wheel);
    REQUIRE(value.value == Approx(0.4f));
    REQUIRE(moves == 1);
    REQUIRE(wheel.wheel.accepted);
}

TEST_CASE("Slider uses the dominant axis of a diagonal wheel gesture")
{
    runtime host_runtime;
    scene host{400, 300};
    auto fader = host.content_item()->add<slider>();
    fader->width = 200;
    fader->to = 100;
    fader->value = 30;
    fader->step_size = 10;
    fader->wheel_enabled = true;
    int moves = 0;
    fader->moved += [&] { ++moves; };

    event wheel{};
    wheel.type = event_type::wheel;
    wheel.wheel.position = {100, 10};
    SECTION("Horizontal dominates")
    {
        wheel.wheel.angle_delta = {1, -.25f};
        host.send_event(wheel);
        REQUIRE(*fader->value == 40);
    }
    SECTION("Vertical dominates")
    {
        wheel.wheel.angle_delta = {-.25f, 1};
        host.send_event(wheel);
        REQUIRE(*fader->value == 40);
    }
    SECTION("A tie uses the vertical component")
    {
        wheel.wheel.angle_delta = {1, -1};
        host.send_event(wheel);
        REQUIRE(*fader->value == 20);
    }
    REQUIRE(moves == 1);
    REQUIRE(wheel.wheel.accepted);
}

TEST_CASE("slider keeps a value binding when it clamps or moves the value")
{
    runtime host_runtime;
    scene host{400, 300};
    property<unit> source{150};
    auto owned_slider = make_ptr<driven_slider>();
    auto& slider = *owned_slider;
    slider.width = 118;
    slider.height = 18;
    slider.from = 0;
    slider.to = 100;
    slider.step_size = 5;
    slider.value = BIND_EQ(source);
    host.content_item()->add(owned_slider);
    slider.focus = true;
    REQUIRE(slider.value == 100.0f);
    source = 40;
    REQUIRE(slider.value == 40.0f);

    // Like QQuickSlider::setTo/setFrom, the range clamps the current value
    // only; widening it again does not restore the source.
    source = 80;
    slider.to = 50;
    REQUIRE(slider.value == 50.0f);
    slider.to = 100;
    REQUIRE(slider.value == 50.0f);
    source = 70;
    REQUIRE(slider.value == 70.0f);

    slider.key(key_code::right);
    REQUIRE(slider.value == 75.0f);
    source = 20;
    REQUIRE(slider.value == 20.0f);

    slider.press(59, 9);
    slider.release(59, 9);
    REQUIRE(slider.value == 50.0f);
    source = 35;
    REQUIRE(slider.value == 35.0f);

    slider.increase();
    REQUIRE(slider.value == 40.0f);
    source = 10;
    REQUIRE(slider.value == 10.0f);
}

TEST_CASE("progress bar keeps a value binding when it clamps the value")
{
    property<unit> source{2};
    trackable<progress_bar> bar;
    bar->value = BIND_EQ(source);
    REQUIRE(bar->value == 1.0f);
    source = 0.25f;
    REQUIRE(bar->value == 0.25f);
    bar->to = 0.1f;
    REQUIRE(bar->value == Approx(0.1f));
    bar->to = 1;
    source = 0.5f;
    REQUIRE(bar->value == 0.5f);
}
