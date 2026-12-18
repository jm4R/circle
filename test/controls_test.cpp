#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/switch_control.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>

#include "sk_color_pixel.hpp"
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

using namespace circle;

namespace {

SkColor center_pixel(button& value)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(100, 40));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context context;
    context.canvas = surface->getCanvas();
    context.surface = surface.get();
    value.render(context);

    SkColor result{};
    REQUIRE(surface->readPixels(sk_color_pixel_info(), &result, sizeof(result),
                                50, 18));
    return result;
}

template <typename T>
class driven : public T
{
public:
    void move(float x, float y)
    {
        send_pointer(pointer_event_type::move, x, y);
    }

    void press(float x, float y)
    {
        send_pointer(pointer_event_type::press, x, y);
    }

    void release(float x, float y)
    {
        send_pointer(pointer_event_type::release, x, y);
    }

    void key(key_code code)
    {
        key_event ev{code};
        this->key_pressed(ev);
        this->key_released(ev);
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
        this->on_event(ev);
    }
};

} // namespace

TEST_CASE("button activates on a completed click")
{
    auto control = make_ptr<driven<button>>();
    control->width = 100;
    control->height = 36;
    int clicks = 0;
    control->clicked += [&] { ++clicks; };

    control->press(10, 10);
    REQUIRE(control->pressed);
    REQUIRE(control->focus);
    control->release(10, 10);

    REQUIRE_FALSE(control->pressed);
    REQUIRE(clicks == 1);
}

TEST_CASE("button release cancellation and hold follow the gesture")
{
    runtime host_runtime;
    driven<button> control;
    control.width = 100;
    control.height = 36;
    int releases = 0;
    int cancels = 0;
    int holds = 0;
    int clicks = 0;
    control.released += [&] { ++releases; };
    control.canceled += [&] { ++cancels; };
    control.press_and_hold += [&] { ++holds; };
    control.clicked += [&] { ++clicks; };
    control.press(10, 10);
    REQUIRE(control.focus_reason == focus_reason::mouse);
    control.release(10, 10);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
    control.press(10, 10);
    control.release(120, 10);
    REQUIRE(cancels == 1);
    control.press(10, 10);
    host_runtime.advance(std::chrono::milliseconds{800});
    REQUIRE(holds == 1);
    control.release(10, 10);
    REQUIRE(releases == 2);
    REQUIRE(clicks == 1);
    control.press(10, 10);
    control.enabled = false;
    REQUIRE(cancels == 2);
    host_runtime.advance(std::chrono::milliseconds{1000});
    REQUIRE(holds == 1);
}

TEST_CASE("Control observes reasons for focus entering and leaving")
{
    runtime host_runtime;
    scene view{200, 100};
    auto first = view.content_item()->add<button>();
    auto second = view.content_item()->add<button>();
    first->force_active_focus(focus_reason::tab);
    REQUIRE(first->focus_reason == focus_reason::tab);
    second->force_active_focus(focus_reason::shortcut);
    REQUIRE(first->focus_reason == focus_reason::shortcut);
    REQUIRE(second->focus_reason == focus_reason::shortcut);
    REQUIRE_FALSE(first->focus);
}

TEST_CASE("button flat and highlighted states match the QML surface")
{
    trackable<button> control;
    control->width = 100;
    control->height = 36;
    REQUIRE_FALSE(*control->flat);
    REQUIRE_FALSE(*control->highlighted);

    const auto initial_revision = control->visual_revision();
    control->flat = true;
    REQUIRE(control->visual_revision() > initial_revision);
    REQUIRE(center_pixel(*control) == SK_ColorTRANSPARENT);

    control->highlighted = true;
    const auto accent = light_theme().accent;
    REQUIRE(center_pixel(*control) ==
            SkColorSetARGB(accent.a, accent.r, accent.g, accent.b));
}

TEST_CASE("checked button is drawn like a highlighted one")
{
    trackable<button> control;
    control->width = 100;
    control->height = 36;
    control->flat = true;
    control->checkable = true;
    control->checked = true;
    const auto accent = light_theme().accent;
    REQUIRE(center_pixel(*control) ==
            SkColorSetARGB(accent.a, accent.r, accent.g, accent.b));

    control->checked = false;
    REQUIRE(center_pixel(*control) == SK_ColorTRANSPARENT);
}

TEST_CASE("button cancels a click released outside")
{
    driven<button> control;
    control.width = 100;
    control.height = 36;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    control.press(10, 10);
    control.move(120, 10);
    control.release(120, 10);

    REQUIRE_FALSE(control.hovered);
    REQUIRE(clicks == 0);
}

TEST_CASE("disabled button cannot activate")
{
    driven<button> control;
    control.width = 100;
    control.height = 36;
    control.enabled = false;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    control.press(10, 10);
    control.release(10, 10);
    REQUIRE_FALSE(control.pressed);
    REQUIRE(clicks == 0);
}

TEST_CASE("button supports keyboard activation")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_control = make_ptr<driven<button>>();
    auto& control = *owned_control;
    host.content_item()->add(owned_control);
    control.focus = true;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    // Like Qt Quick Controls, Space clicks a button; Return and Enter do not.
    control.key(key_code::space);
    control.key(key_code::return_key);
    control.key(key_code::keypad_enter);
    REQUIRE(clicks == 1);
}

TEST_CASE("check box and switch toggle on activation")
{
    runtime host_runtime;
    scene host{400, 300};
    driven<check_box> check;
    check.width = 120;
    check.height = 24;
    check.press(5, 5);
    check.release(5, 5);
    REQUIRE(check.checked);

    auto owned_toggle = make_ptr<driven<switch_control>>();
    auto& toggle = *owned_toggle;
    host.content_item()->add(owned_toggle);
    toggle.focus = true;
    toggle.key(key_code::space);
    REQUIRE(toggle.checked);
}

TEST_CASE("toggled reports interactive checked changes only")
{
    driven<check_box> check;
    check.width = 120;
    check.height = 24;
    int toggles = 0;
    check.toggled += [&] { ++toggles; };

    check.checked = true;
    check.checked = false;
    REQUIRE(toggles == 0);

    check.press(5, 5);
    check.release(5, 5);
    REQUIRE(check.checked);
    REQUIRE(toggles == 1);
}

TEST_CASE("toggle flips checked without toggled and keeps a binding")
{
    property<bool> source{false};
    trackable<button> plain;
    plain->checked = BIND_EQ(source);
    int toggles = 0;
    plain->toggled += [&] { ++toggles; };

    plain->toggle();
    REQUIRE(plain->checked);
    REQUIRE_FALSE(plain->checkable);
    REQUIRE(toggles == 0);

    source = true;
    source = false;
    REQUIRE_FALSE(plain->checked);
}

TEST_CASE("check box keeps checked and check_state bindings when it toggles")
{
    property<bool> source{false};
    driven<check_box> box;
    box.width = 120;
    box.height = 24;
    box.checked = BIND_EQ(source);

    box.press(5, 5);
    box.release(5, 5);
    REQUIRE(box.checked);
    source = true;
    source = false;
    REQUIRE_FALSE(box.checked);

    // QQuickCheckBox::setCheckState updates checked through setChecked.
    box.check_state = check_state::partially_checked;
    REQUIRE_FALSE(box.checked);
    source = true;
    REQUIRE(box.checked);

    property<check_state> state_source{check_state::unchecked};
    driven<check_box> tristate_box;
    tristate_box.width = 120;
    tristate_box.height = 24;
    tristate_box.tristate = true;
    tristate_box.check_state = BIND_EQ(state_source);
    tristate_box.press(5, 5);
    tristate_box.release(5, 5);
    REQUIRE(tristate_box.check_state == check_state::partially_checked);
    state_source = check_state::checked;
    REQUIRE(tristate_box.check_state == check_state::checked);

    tristate_box.checked = false;
    REQUIRE(tristate_box.check_state == check_state::unchecked);
    state_source = check_state::partially_checked;
    REQUIRE(tristate_box.check_state == check_state::partially_checked);
}

TEST_CASE("radio buttons are auto-exclusive among siblings")
{
    auto parent = make_ptr<item>();
    auto first = make_ptr<driven<radio_button>>();
    auto second = make_ptr<driven<radio_button>>();
    auto separate = make_ptr<driven<radio_button>>();
    separate->auto_exclusive = false;
    parent->add(first);
    parent->add(second);
    parent->add(separate);

    first->checked = true;
    separate->checked = true;
    second->checked = true;

    REQUIRE_FALSE(first->checked);
    REQUIRE(second->checked);
    REQUIRE(separate->checked);
}

TEST_CASE("button family publishes useful implicit sizes")
{
    trackable<button> push;
    trackable<check_box> check;
    trackable<radio_button> radio;
    trackable<switch_control> toggle;

    push->text = "Continue";
    check->text = radio->text = toggle->text = "Option";

    REQUIRE(push->implicit_width >= 72);
    REQUIRE(push->implicit_height == light_theme().control_height);
    REQUIRE(check->implicit_width > light_theme().indicator_size);
    REQUIRE(radio->implicit_width > light_theme().indicator_size);
    REQUIRE(toggle->implicit_width > light_theme().indicator_size);
}

TEST_CASE("check box check_state mirrors checked and cycles when tristate")
{
    auto box = make_ptr<driven<check_box>>();
    box->width = 120;
    box->height = 24;
    int toggles = 0;
    box->toggled += [&] { ++toggles; };

    box->checked = true;
    REQUIRE(box->check_state == check_state::checked);
    box->check_state = check_state::partially_checked;
    REQUIRE_FALSE(*box->checked);
    box->check_state = check_state::checked;
    REQUIRE(*box->checked);

    box->press(5, 5);
    box->release(5, 5);
    REQUIRE(box->check_state == check_state::unchecked);

    box->tristate = true;
    box->press(5, 5);
    box->release(5, 5);
    REQUIRE(box->check_state == check_state::partially_checked);
    REQUIRE_FALSE(*box->checked);
    box->press(5, 5);
    box->release(5, 5);
    REQUIRE(box->check_state == check_state::checked);
    box->press(5, 5);
    box->release(5, 5);
    REQUIRE(box->check_state == check_state::unchecked);
    // Like QQuickCheckBox, only the non-tristate click emitted toggled.
    REQUIRE(toggles == 1);
}

TEST_CASE("Control implicit widths follow real text metrics")
{
    runtime host_runtime;
    trackable<button> wide;
    wide->text = "WWWWWWWW";
    trackable<button> narrow;
    narrow->text = "iiiiiiii";
    REQUIRE(*wide->implicit_width > *narrow->implicit_width + 40);

    trackable<check_box> wide_box;
    wide_box->text = "WWWWWWWW";
    trackable<check_box> narrow_box;
    narrow_box->text = "iiiiiiii";
    REQUIRE(*wide_box->implicit_width > *narrow_box->implicit_width + 40);
}

TEST_CASE("button double click emits double_clicked instead of a second click")
{
    runtime host_runtime;
    scene view{200, 100};
    auto target = view.content_item()->add<button>();
    target->width = 100;
    target->height = 36;
    int clicks = 0;
    int doubles = 0;
    target->clicked += [&] { ++clicks; };

    const auto send = [&](pointer_event_type type, std::uint8_t count) {
        pointer_event ev;
        ev.type = type;
        ev.position = {10, 10};
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        ev.click_count = count;
        view.send_pointer_event(ev);
    };
    const auto double_click = [&] {
        send(pointer_event_type::press, 1);
        send(pointer_event_type::release, 1);
        send(pointer_event_type::press, 2);
        send(pointer_event_type::release, 2);
    };

    double_click();
    REQUIRE(clicks == 2);

    clicks = 0;
    target->double_clicked += [&] { ++doubles; };
    double_click();
    REQUIRE(clicks == 1);
    REQUIRE(doubles == 1);
}

TEST_CASE("Control labels break lines at newlines like Qt")
{
    runtime host_runtime;
    trackable<button> single;
    single->text = "Line";
    trackable<button> wide;
    wide->text = "Longer line";
    trackable<button> double_line;
    double_line->text = "Line\nLonger line";
    REQUIRE(*double_line->implicit_width == Approx(*wide->implicit_width));
    REQUIRE(*double_line->implicit_height > *single->implicit_height + 10);

    trackable<check_box> box;
    box->text = "One";
    const auto one_line = *box->implicit_height;
    box->text = "One\nTwo\nThree";
    REQUIRE(*box->implicit_height > one_line + 20);
}

TEST_CASE("indicator controls grow with a label font taller than the theme "
          "height")
{
    runtime host_runtime;
    scene view{400, 300};
    auto palette = light_theme();
    palette.control_font_size = 28;
    view.theme = palette;
    auto box = view.content_item()->add<check_box>();
    box->text = "Check";
    auto radio = view.content_item()->add<radio_button>();
    radio->text = "Radio";
    auto toggle = view.content_item()->add<switch_control>();
    toggle->text = "Switch";

    // Qt: max(background, content + padding, indicator + padding).
    trackable<circle::text> line;
    line->text = "Check";
    line->font.pixel_size = 28;
    REQUIRE(*line->implicit_height > palette.small_control_height);
    REQUIRE(*box->implicit_height == Approx(*line->implicit_height));
    REQUIRE(*radio->implicit_height == Approx(*line->implicit_height));
    REQUIRE(*toggle->implicit_height == Approx(*line->implicit_height));

    palette.control_font_size = 14;
    view.theme = palette;
    REQUIRE(*box->implicit_height == Approx(palette.small_control_height));
    REQUIRE(*toggle->implicit_height == Approx(palette.small_control_height));
}

TEST_CASE("held button is pressed only while the pointer is over it like Qt")
{
    auto box = make_ptr<driven<button>>();
    box->width = 100;
    box->height = 40;
    std::string log;
    box->pressed.value_changed() +=
        [&](bool value) { log += value ? "+" : "-"; };
    box->released += [&] { log += "R"; };
    box->canceled += [&] { log += "X"; };
    box->clicked += [&] { log += "C"; };

    box->press(10, 10);
    box->move(200, 10);
    box->release(200, 10);
    REQUIRE(log == "+-X");

    log.clear();
    box->press(10, 10);
    box->move(200, 10);
    box->move(10, 10);
    box->release(10, 10);
    REQUIRE(log == "+-+-RC");
}

TEST_CASE("auto-repeat buttons click repeatedly while held like Qt")
{
    runtime host_runtime;
    scene host{200, 100};
    auto owned = make_ptr<driven<button>>();
    auto& stepper = *owned;
    stepper.width = 60;
    stepper.height = 30;
    stepper.auto_repeat = true;
    host.content_item()->add(owned);
    int clicks = 0;
    int holds = 0;
    stepper.clicked += [&] { ++clicks; };
    stepper.press_and_hold += [&] { ++holds; };

    const auto run_for = [&](int milliseconds) {
        for (int elapsed = 0; elapsed < milliseconds; elapsed += 10)
        {
            host_runtime.advance(std::chrono::milliseconds{10});
        }
    };
    stepper.press(5, 5);
    run_for(350);
    REQUIRE(clicks == 0);
    run_for(100);
    REQUIRE(clicks == 1);
    run_for(600);
    REQUIRE(clicks == 7);
    stepper.release(5, 5);
    REQUIRE(clicks == 8);
    REQUIRE(holds == 0);
}

TEST_CASE("control labels align right-to-left text at the right like Qt")
{
    // Qt: the Text of a CheckBox, RadioButton, Switch and GroupBox title and
    // the TextField of a ComboBox have no explicit alignment, so right-to-left
    // text aligns right; the indicator stays at the left.
    runtime host_runtime;
    scene view{400, 360};
    auto box = view.content_item()->add<check_box>();
    auto radio = view.content_item()->add<radio_button>();
    auto toggle = view.content_item()->add<switch_control>();
    auto group = view.content_item()->add<group_box>();
    auto combo = view.content_item()->add<combo_box>();
    const std::vector<item*> controls{box.get(), radio.get(), toggle.get(),
                                      group.get(), combo.get()};
    for (std::size_t index = 0; index < controls.size(); ++index)
    {
        controls[index]->y = static_cast<unit>(index) * 70;
        controls[index]->width = 300;
        controls[index]->height = 40;
    }
    const auto set_labels = [&](const std::string& value) {
        box->text = value;
        radio->text = value;
        toggle->text = value;
        group->title = value;
        combo->model = std::vector<std::string>{value};
        combo->current_index = 0;
    };

    raster_target target{400, 360};
    // First and last columns with label ink between the indicator and the
    // combo arrow, in the label rows of a control.
    const auto ink = [&](const item& control, int top, int bottom) {
        int first = -1, last = -1;
        for (int y = int(*control.y) + top; y < int(*control.y) + bottom; ++y)
        {
            const auto* row =
                static_cast<const std::uint8_t*>(target.pixels()) +
                y * target.row_bytes();
            const int right = &control == combo.get() ? 270 : 296;
            for (int x = 40; x < right; ++x)
            {
                const auto* p = row + x * 4;
                if (p[0] + p[1] + p[2] < 300)
                {
                    first = first < 0 ? x : std::min(first, x);
                    last = std::max(last, x);
                }
            }
        }
        return std::pair<int, int>{first, last};
    };
    const auto label_rows = [&](const item& control) {
        return &control == group.get() ? std::pair{2, 24} : std::pair{8, 32};
    };

    set_labels("משלוח");
    REQUIRE(view.render(target) == render_result::rendered);
    for (auto* control : controls)
    {
        const auto [top, bottom] = label_rows(*control);
        const auto [first, last] = ink(*control, top, bottom);
        INFO("control at y " << *control->y);
        CHECK(first > 150);
    }

    set_labels("Shipping");
    REQUIRE(view.render(target) == render_result::rendered);
    for (auto* control : controls)
    {
        const auto [top, bottom] = label_rows(*control);
        const auto [first, last] = ink(*control, top, bottom);
        INFO("control at y " << *control->y);
        CHECK(first < 100);
        CHECK(last < 150);
    }
}
