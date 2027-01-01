#include <circle/behavior.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/control.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/rectangle.hpp>

#include <catch2/catch.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/shortcut.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("Transitions retain publication when a suspended Behavior is removed")
{
    runtime host_runtime;
    auto value = make_ptr<popup>();
    property<unit> opacity{.8f};
    value->opacity = BIND_EQ(opacity);
    auto controller = std::make_unique<behavior<unit>>(value->opacity,
                                                 make_ptr<number_animation>());
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, {}, 0, 100);
    value->exit = exit;
    value->open();
    value->close();
    host_runtime.advance(std::chrono::milliseconds{50});
    SECTION("destroyed")
    {
        controller.reset();
    }
    SECTION("detached")
    {
        controller->detach();
        REQUIRE_FALSE(controller->attached());
    }
    opacity = .6f;
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE_FALSE(value->visible);
    REQUIRE(*value->opacity == Approx(.6f));
    opacity = .3f;
    REQUIRE(*value->opacity == Approx(.3f));
    REQUIRE_NOTHROW(
        value->behavior_on(value->opacity, make_ptr<number_animation>()));
}

TEST_CASE("Popup transitions preserve presentation bindings and Behavior")
{
    runtime host_runtime;
    property<unit> opacity{.75f}, scale{1.25f};
    auto value = make_ptr<popup>();
    value->opacity = BIND_EQ(opacity);
    value->scale = BIND_EQ(scale);
    auto enter = make_ptr<transition>();
    auto exit = make_ptr<transition>();
    bool with_behavior = false;
    SECTION("without transitions") {}
    SECTION("unrelated geometry transition")
    {
        enter->animate(&item::x, 0, 10, 100);
        exit->animate(&item::x, 10, 0, 100);
        value->enter = enter;
        value->exit = exit;
    }
    SECTION("presentation transition")
    {
        enter->animate(&item::opacity, 0, {}, 100);
        enter->animate(&item::scale, .5f, {}, 100);
        exit->animate(&item::opacity, {}, 0, 100);
        exit->animate(&item::scale, {}, .5f, 100);
        value->enter = enter;
        value->exit = exit;
    }
    SECTION("transition temporarily overrides Behavior")
    {
        auto animator = make_ptr<number_animation>();
        animator->duration = 50;
        value->behavior_on(value->opacity, std::move(animator));
        enter->animate(&item::opacity, 0, {}, 100);
        exit->animate(&item::opacity, {}, 0, 100);
        value->enter = enter;
        value->exit = exit;
        with_behavior = true;
    }
    value->open();
    host_runtime.advance(std::chrono::milliseconds{50});
    opacity = .6f;
    scale = 1.5f;
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(*value->opacity == Approx(.6f));
    REQUIRE(*value->scale == Approx(1.5f));
    value->close();
    host_runtime.advance(std::chrono::milliseconds{50});
    opacity = .4f;
    scale = 1.75f;
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE_FALSE(value->visible);
    REQUIRE(*value->opacity == Approx(.4f));
    REQUIRE(*value->scale == Approx(1.75f));
    opacity = .8f;
    scale = 2.f;
    if (with_behavior)
    {
        REQUIRE(*value->opacity == Approx(.4f));
        host_runtime.advance(std::chrono::milliseconds{50});
    }
    REQUIRE(*value->opacity == Approx(.8f));
    REQUIRE(*value->scale == Approx(2.f));
}

TEST_CASE(
    "Popup close is idempotent after synchronous and asynchronous transitions")
{
    runtime host_runtime;
    trackable<popup> value;
    auto transition = make_ptr<circle::transition>();
    transition->animate(&item::opacity, 0, 1, 10);
    SECTION("animated") {}
    SECTION("disabled")
    {
        transition->enabled = false;
    }
    SECTION("empty")
    {
        transition = make_ptr<circle::transition>();
    }
    value->enter = transition;
    value->exit = transition;
    int closes = 0, hides = 0;
    value->closed += [&] { ++closes; };
    value->about_to_hide += [&] { ++hides; };
    value->open();
    host_runtime.advance(std::chrono::milliseconds{10});
    value->close();
    host_runtime.advance(std::chrono::milliseconds{10});
    value->close();
    host_runtime.advance(std::chrono::milliseconds{10});
    REQUIRE_FALSE(value->visible);
    REQUIRE(closes == 1);
    REQUIRE(hides == 1);
}

TEST_CASE("A synchronously closed Popup can reopen in its closed callback")
{
    trackable<popup> value;
    auto transition = make_ptr<circle::transition>();
    transition->enabled = false;
    value->enter = transition;
    value->exit = transition;
    value->closed += [&] { value->open(); };
    value->open();
    value->close();
    REQUIRE(value->opened);
    REQUIRE(value->visible);
}

TEST_CASE("Popup release-outside policy observes gestures grabbed by children")
{
    runtime host_runtime;
    scene view{400, 300};
    auto popup = view.content_item()->add<circle::popup>();
    popup->width = popup->height = 100;
    popup->modal = true;
    popup->close_policy = popup::close_on_release_outside;
    auto child = popup->add<control>();
    child->width = child->height = 80;
    popup->open();
    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.position = {20, 20};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    view.send_pointer_event(pointer);
    REQUIRE(child->pressed);
    pointer.position = {200, 200};
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    REQUIRE_FALSE(popup->opened);
}

TEST_CASE("Popup transitions delay opened and closed and restore presentation")
{
    runtime host_runtime;
    trackable<popup> value;
    auto enter = make_ptr<transition>();
    enter->animate(&item::opacity, 0, 1, 100);
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, {}, 0, 100);
    value->enter = enter;
    value->exit = exit;
    int closes = 0;
    value->closed += [&] { ++closes; };
    value->open();
    REQUIRE(value->visible);
    REQUIRE_FALSE(value->opened);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE(value->opened);
    value->close();
    REQUIRE_FALSE(value->opened);
    REQUIRE(value->visible);
    REQUIRE(closes == 0);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(value->visible);
    REQUIRE(closes == 1);
    REQUIRE(*value->opacity == 1);
}

TEST_CASE("Popup outside-parent policy tests its original visual parent")
{
    runtime host_runtime;
    scene view{400, 300};
    auto parent = view.content_item()->add<item>();
    parent->width = parent->height = 200;
    auto value = parent->add<popup>();
    value->width = value->height = 40;
    value->close_policy = popup::close_on_press_outside_parent;
    value->open();
    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    pointer.position = {100, 100};
    view.send_pointer_event(pointer);
    REQUIRE(value->opened);
    view.cancel_pointer_sequence();
    pointer.position = {250, 250};
    view.send_pointer_event(pointer);
    REQUIRE_FALSE(value->opened);
    REQUIRE_FALSE(*value->dim);
    value->modal = true;
    REQUIRE(*value->dim);
    value->dim = false;
    value->modal = false;
    value->modal = true;
    REQUIRE_FALSE(*value->dim);
}

TEST_CASE("A press closing a non-modal popup reaches the content below")
{
    runtime host_runtime;
    scene view{400, 300};
    auto target = view.content_item()->add<control>();
    target->x = target->y = 200;
    target->width = target->height = 80;
    auto value = view.content_item()->add<popup>();
    value->width = value->height = 100;
    value->open();
    const auto press = [&](float x, float y) {
        pointer_event pointer;
        pointer.type = pointer_event_type::press;
        pointer.button = mouse_button::left;
        pointer.buttons = mouse_buttons::left;
        pointer.position = {x, y};
        view.send_pointer_event(pointer);
    };
    const auto release = [&](float x, float y) {
        pointer_event pointer;
        pointer.type = pointer_event_type::release;
        pointer.button = mouse_button::left;
        pointer.position = {x, y};
        view.send_pointer_event(pointer);
    };

    press(220, 220);
    REQUIRE_FALSE(value->opened);
    REQUIRE(target->pressed);
    release(220, 220);

    value->modal = true;
    value->open();
    press(220, 220);
    REQUIRE_FALSE(value->opened);
    REQUIRE_FALSE(target->pressed);
    release(220, 220);
}

TEST_CASE("Reopening a popup raises it above older popups at the same z")
{
    runtime host_runtime;
    scene view{400, 300};
    auto settings = view.content_item()->add<popup>();
    auto preview = view.content_item()->add<popup>();
    for (auto* value : {settings.get(), preview.get()})
    {
        value->width = 160;
        value->height = 80;
    }
    preview->modal = true;
    settings->open_at(20, 20);
    settings->close();
    preview->open_at(60, 40);
    settings->open();

    popup* expected = settings.get();
    SECTION("same z") {}
    SECTION("theme change")
    {
        view.theme = dark_theme();
    }
    SECTION("explicitly higher z")
    {
        preview->z = 1;
        expected = preview.get();
    }

    REQUIRE(settings->opened);
    REQUIRE(preview->opened);
    pointer_event event;
    event.type = pointer_event_type::press;
    event.position = {100, 60};
    event.button = mouse_button::left;
    event.buttons = mouse_buttons::left;
    view.send_pointer_event(event);
    REQUIRE(detail::popup_of(view.overlay()->find_mouse_target(100, 60)) ==
            expected);
    REQUIRE(settings->opened);
    REQUIRE(preview->opened);
}

TEST_CASE("Pressing another combo box closes the open popup and opens its own")
{
    runtime host_runtime;
    scene view{400, 300};
    auto first = view.content_item()->add<combo_box>();
    auto second = view.content_item()->add<combo_box>();
    for (auto* combo : {first.get(), second.get()})
    {
        combo->width = 120;
        combo->height = 30;
        combo->model = std::vector<std::string>{"One", "Two", "Three"};
    }
    second->x = 200;
    const auto click = [&](float x, float y) {
        pointer_event pointer;
        pointer.type = pointer_event_type::press;
        pointer.button = mouse_button::left;
        pointer.buttons = mouse_buttons::left;
        pointer.position = {x, y};
        view.send_pointer_event(pointer);
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
    };

    click(60, 15);
    REQUIRE(first->popup_open);
    click(260, 15);
    REQUIRE_FALSE(first->popup_open);
    REQUIRE(second->popup_open);
    click(260, 15);
    REQUIRE_FALSE(second->popup_open);
}

TEST_CASE("popup open and close keep visibility and signals in sync")
{
    trackable<popup> value;
    REQUIRE_FALSE(value->opened);
    REQUIRE_FALSE(value->visible);

    int opened = 0;
    int closed = 0;
    value->opened.value_changed() += [&](bool now_opened) {
        if (now_opened)
        {
            ++opened;
        }
    };
    value->closed += [&] { ++closed; };

    value->open_at(12, 34);
    REQUIRE(value->opened);
    REQUIRE(value->visible);
    REQUIRE(value->x == 12.0f);
    REQUIRE(value->y == 34.0f);
    REQUIRE(opened == 1);

    value->close();
    REQUIRE_FALSE(value->opened);
    REQUIRE_FALSE(value->visible);
    REQUIRE(closed == 1);
}

TEST_CASE("popup closes on escape when enabled")
{
    trackable<popup> value;
    value->open();

    key_event ev{key_code::escape, SDL_SCANCODE_ESCAPE, key_modifiers::none,
                 false, false};
    value->key_pressed(ev);

    REQUIRE(ev.accepted);
    REQUIRE_FALSE(value->opened);
}

TEST_CASE("popup can ignore escape")
{
    trackable<popup> value;
    value->close_policy = popup::no_auto_close;
    value->open();

    key_event ev{key_code::escape, SDL_SCANCODE_ESCAPE, key_modifiers::none,
                 false, false};
    value->key_pressed(ev);

    REQUIRE_FALSE(ev.accepted);
    REQUIRE(value->opened);
}

TEST_CASE("popup can be positioned below an anchor")
{
    auto root = make_ptr<item>();
    root->x = 5;
    root->y = 7;
    auto anchor = make_ptr<item>();
    anchor->x = 20;
    anchor->y = 30;
    anchor->height = 10;
    root->add(anchor);

    trackable<popup> value;
    value->open_below(*anchor, 2);

    REQUIRE(value->x == 25.0f);
    REQUIRE(value->y == 49.0f);
    REQUIRE(value->opened);
}

TEST_CASE("Closing a popup that lost focus to another popup keeps that focus")
{
    runtime host_runtime;
    scene view{400, 300};
    auto origin = view.content_item()->add<item>();
    origin->force_active_focus();
    auto first = view.content_item()->add<popup>();
    auto first_entry = first->add<item>();
    auto second = view.content_item()->add<popup>();
    first->focus = true;
    second->focus = true;

    first->open();
    first_entry->force_active_focus();
    REQUIRE(view.active_focus_item().get() == first_entry.get());

    // A dialog opened from a menu item, after which the menu closes.
    second->open();
    REQUIRE(detail::popup_of(view.active_focus_item().get()) == second.get());
    first->close();
    REQUIRE(detail::popup_of(view.active_focus_item().get()) == second.get());

    second->close();
    REQUIRE(view.active_focus_item().get() == origin.get());
}

TEST_CASE("Popup visibility binding survives repeated source changes",
          "[visibility-regression]")
{
    runtime host_runtime;
    property<bool> requested{false};
    scene view{400, 200};
    auto value = view.content_item()->add<popup>();
    value->visible = BIND_EQ(requested);
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        requested = true;
        REQUIRE(value->opened);
        requested = false;
        REQUIRE_FALSE(value->visible);
        REQUIRE_FALSE(value->opened);
    }
}

TEST_CASE("Popup methods and Escape preserve its visibility binding",
          "[visibility-regression]")
{
    runtime host_runtime;
    property<bool> requested{false};
    scene view{400, 200};
    auto value = view.content_item()->add<popup>();
    value->focus = true;
    value->visible = BIND_EQ(requested);
    requested = true;
    REQUIRE(value->opened);
    SECTION("Close method")
    {
        value->close();
    }
    SECTION("Escape key")
    {
        key_event key;
        key.key = key_code::escape;
        view.send_key_event(key);
        REQUIRE(key.accepted);
    }
    REQUIRE_FALSE(value->visible);
    REQUIRE(requested);
    requested = false;
    requested = true;
    REQUIRE(value->opened);
}

TEST_CASE("Popup visibility publishes only actual transition boundaries",
          "[visibility-regression]")
{
    runtime host_runtime;
    property<bool> requested{false};
    scene view{400, 200};
    auto value = view.content_item()->add<popup>();
    auto enter = make_ptr<transition>();
    auto exit = make_ptr<transition>();
    enter->animate(&item::opacity, 0, 1, 100);
    exit->animate(&item::opacity, 1, 0, 100);
    value->enter = enter;
    value->exit = exit;
    value->visible = BIND_EQ(requested);
    std::vector<bool> visibility;
    value->visible.value_changed() +=
        [&](bool visible) { visibility.push_back(visible); };
    requested = true;
    REQUIRE(value->visible);
    REQUIRE_FALSE(value->opened);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE(value->opened);
    requested = false;
    REQUIRE_FALSE(value->opened);
    REQUIRE(value->visible);
    REQUIRE(visibility == std::vector<bool>{true});
    host_runtime.advance(std::chrono::milliseconds{25});
    requested = true;
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE(value->opened);
    REQUIRE(visibility == std::vector<bool>{true});
    requested = false;
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(value->visible);
    REQUIRE(visibility == (std::vector<bool>{true, false}));
}

TEST_CASE("Local ToolTip visible binding honors delay and survives timeout",
          "[visibility-regression]")
{
    runtime host_runtime;
    property<bool> requested{false};
    scene view{400, 200};
    auto tip = view.content_item()->add<tool_tip>();
    tip->delay = 50;
    tip->timeout = 100;
    tip->visible = BIND_EQ(requested);
    requested = true;
    REQUIRE_FALSE(tip->visible);
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(tip->visible);
    REQUIRE(requested);
    requested = false;
    requested = true;
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(tip->opened);
    requested = false;
    REQUIRE_FALSE(tip->visible);
}

TEST_CASE(
    "Local ToolTip inherited methods honor delay and pending cancellation",
    "[visibility-regression]")
{
    runtime host_runtime;
    scene view{400, 200};
    auto tip = view.content_item()->add<tool_tip>();
    tip->delay = 50;
    int shows = 0;
    tip->about_to_show += [&] { ++shows; };
    popup* base = tip.get();
    SECTION("Derived reference")
    {
        tip->open();
    }
    SECTION("Base reference")
    {
        base->open();
    }
    REQUIRE_FALSE(tip->visible);
    host_runtime.advance(std::chrono::milliseconds{25});
    base->close();
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(tip->visible);
    REQUIRE(shows == 0);
    base->open();
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(tip->opened);
    REQUIRE(shows == 1);
}

TEST_CASE("Open popups block window shortcuts like Qt Quick Controls")
{
    runtime host_runtime;
    scene view{400, 200};
    shortcut undo{view};
    shortcut global{view};
    undo.sequence = "Ctrl+Z";
    global.sequence = "Ctrl+Q";
    global.context = shortcut::shortcut_context::application_shortcut;
    int undos = 0, globals = 0;
    undo.activated += [&] { ++undos; };
    global.activated += [&] { ++globals; };
    const auto press = [&](char letter) {
        key_event key{static_cast<key_code>(letter)};
        key.modifiers = key_modifiers::left_control;
        view.send_key_event(key);
    };

    auto menu_like = view.content_item()->add<popup>();
    auto tip = view.content_item()->add<tool_tip>();
    auto combo = view.content_item()->add<combo_box>();
    combo->model = std::vector<std::string>{"a", "b"};

    menu_like->open();
    press('z');
    press('q');
    REQUIRE(undos == 0);
    REQUIRE(globals == 1);

    menu_like->close_policy = popup::close_on_press_outside;
    press('z');
    REQUIRE(undos == 1);
    menu_like->modal = true;
    press('z');
    REQUIRE(undos == 1);
    menu_like->close();
    press('z');
    REQUIRE(undos == 2);

    tip->delay = 0;
    tip->open();
    REQUIRE(tip->visible);
    press('z');
    REQUIRE(undos == 3);
    tip->close();

    combo->popup_open = true;
    press('z');
    REQUIRE(undos == 3);
    combo->popup_open = false;
    press('z');
    REQUIRE(undos == 4);
}

TEST_CASE("A centered popup keeps its exact half size")
{
    // Measured with Qt Quick Controls 6.10: the overlay center is rounded,
    // the popup's own half size is not.
    runtime host_runtime;
    scene view{801, 601};
    auto value = view.content_item()->add<popup>();
    value->width = 375;
    value->height = 101;
    value->anchors.center_in(view.overlay());
    value->open();

    REQUIRE(*value->x == 213.5f);
    REQUIRE(*value->y == 250.5f);
}

TEST_CASE("A popup takes its implicit size from its single child")
{
    // Measured with Qt Quick Controls 6.10: the content size is the implicit
    // size of the only child of the content item plus padding; with several
    // children it is zero.
    runtime host_runtime;
    scene view{800, 600};
    auto value = view.content_item()->add<popup>();
    REQUIRE(*value->padding == light_theme().horizontal_padding);
    REQUIRE(*value->implicit_width == *value->padding * 2);
    value->padding = 0;
    REQUIRE(*value->implicit_width == 0);
    REQUIRE(*value->implicit_height == 0);

    auto content = value->add<rectangle>();
    content->x = 30;
    content->implicit_width = 100;
    content->implicit_height = 50;
    value->open();
    REQUIRE(*value->implicit_width == 100);
    REQUIRE(*value->implicit_height == 50);
    REQUIRE(*value->width == 100);
    REQUIRE(*value->height == 50);

    content->implicit_width = 300;
    REQUIRE(*value->width == 300);

    view.theme = dark_theme();
    REQUIRE(*value->implicit_width == 300);
    REQUIRE(*value->implicit_height == 50);

    auto second = value->add<rectangle>();
    second->implicit_width = 70;
    REQUIRE(*value->implicit_width == 0);
    REQUIRE(*value->implicit_height == 0);
}
