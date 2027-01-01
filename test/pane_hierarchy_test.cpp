#include <circle/controls/button.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <type_traits>

using namespace circle;

namespace {

void send(scene& view, pointer_event_type type, float x, float y)
{
    pointer_event event;
    event.type = type;
    event.id = 1;
    event.position = {x, y};
    event.button = type == pointer_event_type::move ? mouse_button::none
                                                    : mouse_button::left;
    event.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                      : mouse_buttons::none;
    view.send_pointer_event(event);
}

void click(scene& view, float x, float y)
{
    send(view, pointer_event_type::press, x, y);
    send(view, pointer_event_type::release, x, y);
}

rect geometry(const item& value)
{
    return {*value.x, *value.y, *value.width, *value.height};
}

} // namespace

// Expected values were measured with Qt 6.10.3.
TEST_CASE("tool_bar is a pane without padding", "[pane]")
{
    STATIC_REQUIRE(std::is_base_of_v<pane, tool_bar>);
    runtime host;
    scene view{300, 200};
    auto under = view.content_item()->add<mouse_area>();
    under->width = 300;
    under->height = 200;
    int presses = 0;
    under->clicked += [&](mouse_event&) { ++presses; };

    auto bar = view.content_item()->add<tool_bar>();
    const unit height = light_theme().control_height;
    CHECK(*bar->padding == 0);
    CHECK(*bar->implicit_height == height);
    auto content = bar->add<rectangle>();
    content->implicit_width = 70;
    content->implicit_height = height - 10;
    CHECK(*bar->implicit_width == 70);
    CHECK(*bar->implicit_height == height);
    bar->top_padding = 3;
    CHECK(*bar->implicit_height == height);
    CHECK(*bar->content_item()->y == 3);
    bar->padding = 10;
    CHECK(*bar->implicit_width == 90);
    CHECK(*bar->implicit_height == height + 3);

    view.theme = dark_theme();
    CHECK(*bar->padding == 10);

    click(view, 1, 1);
    CHECK(presses == 0);
    click(view, 200, 1);
    CHECK(presses == 1);
}

TEST_CASE("scroll_area is a pane around a flickable", "[pane]")
{
    STATIC_REQUIRE(std::is_base_of_v<pane, scroll_area>);
    runtime host;
    scene view{400, 500};
    auto area = view.content_item()->add<scroll_area>();
    auto content = area->add<rectangle>();
    content->implicit_width = 300;
    content->implicit_height = 400;
    CHECK(area->content_item() == area->flickable_item());
    CHECK(*area->padding == 0);
    CHECK(*area->implicit_width == 300);
    CHECK(*area->implicit_height == 400);
    area->padding = 10;
    CHECK(*area->implicit_width == 320);
    CHECK(*area->implicit_height == 420);
    CHECK(*area->content_width == 300);

    area->width = area->height = 100;
    CHECK(geometry(*area->flickable_item()) == rect{10, 10, 80, 80});
    auto vertical = area->vertical_scroll_bar();
    auto horizontal = area->horizontal_scroll_bar();
    CHECK(geometry(*vertical) == rect{90, 10, 10, 80});
    CHECK(geometry(*horizontal) == rect{10, 90, 80, 10});
    CHECK(*vertical->size == Approx(0.2f));
    CHECK(*horizontal->size == Approx(80.0f / 300));
    area->left_padding = 30;
    CHECK(geometry(*area->flickable_item()) == rect{30, 10, 60, 80});
    CHECK(geometry(*horizontal) == rect{30, 90, 60, 10});
    CHECK(*area->implicit_width == 340);

    view.theme = dark_theme();
    CHECK(*area->padding == 10);
    CHECK(*area->implicit_width == 340);

    area->implicit_width = 55;
    content->implicit_width = 200;
    area->padding = 5;
    CHECK(*area->implicit_width == 55);
}

TEST_CASE("An editor in a scroll_area adds its padding to the size", "[pane]")
{
    runtime host;
    scene view{400, 300};
    auto area = view.content_item()->add<scroll_area>();
    area->width = 100;
    area->height = 60;
    auto editor = area->add<text_area>();
    editor->text = "a\nb\nc\nd\ne\nf";
    const unit width = *area->implicit_width;
    const unit height = *area->implicit_height;
    CHECK(height == *editor->implicit_height);
    area->padding = 8;
    CHECK(*area->implicit_width == width + 16);
    CHECK(*area->implicit_height == height + 16);
    CHECK(*editor->width >= 84);
}

TEST_CASE("Panes of every kind are focus scopes", "[pane]")
{
    runtime host;
    scene view{300, 200};
    auto area = view.content_item()->add<scroll_area>();
    auto editor = area->add<text_area>();
    editor->focus = true;
    auto bar = view.content_item()->add<tool_bar>();
    auto field = bar->add<text_field>();
    field->focus = true;
    CHECK_FALSE(editor->active_focus);
    CHECK_FALSE(field->active_focus);
    area->focus = true;
    CHECK(editor->active_focus);
    field->force_active_focus();
    CHECK(field->active_focus);
    CHECK(bar->active_focus);
    CHECK_FALSE(editor->active_focus);
}

TEST_CASE("scroll_area reports hover and keeps presses on its padding",
          "[pane]")
{
    runtime host;
    scene view{300, 200};
    auto under = view.content_item()->add<mouse_area>();
    under->width = 300;
    under->height = 200;
    int clicks = 0;
    under->clicked += [&](mouse_event&) { ++clicks; };
    auto area = view.content_item()->add<scroll_area>();
    area->width = area->height = 100;
    area->padding = 10;
    send(view, pointer_event_type::move, 50, 50);
    CHECK(area->hovered);
    click(view, 2, 2);
    CHECK(clicks == 0);
    send(view, pointer_event_type::move, 200, 150);
    CHECK_FALSE(area->hovered);
}

TEST_CASE("hover_enabled turns hovered off", "[control]")
{
    runtime host;
    scene view{300, 200};
    auto under = view.content_item()->add<button>();
    under->width = under->height = 100;
    auto top = view.content_item()->add<button>();
    top->width = top->height = 100;
    send(view, pointer_event_type::move, 10, 10);
    CHECK(top->hovered);
    CHECK_FALSE(under->hovered);
    top->hover_enabled = false;
    CHECK_FALSE(top->hovered);
    send(view, pointer_event_type::move, 12, 12);
    CHECK_FALSE(top->hovered);
    CHECK(under->hovered);
    int clicks = 0;
    top->clicked += [&] { ++clicks; };
    send(view, pointer_event_type::press, 12, 12);
    CHECK(top->pressed);
    CHECK_FALSE(top->hovered);
    send(view, pointer_event_type::release, 12, 12);
    CHECK(clicks == 1);
    top->hover_enabled = true;
    CHECK_FALSE(top->hovered);
    send(view, pointer_event_type::move, 14, 12);
    CHECK(top->hovered);
}

TEST_CASE("combo_box opens by a click without hover", "[control]")
{
    runtime host;
    scene view{300, 200};
    auto box = view.content_item()->add<combo_box>();
    box->model = std::vector<std::string>{"a", "b"};
    box->hover_enabled = false;
    click(view, 10, 10);
    CHECK(box->popup_open);
}

TEMPLATE_TEST_CASE("Text controls have a focus policy", "[control]", text_field,
                   text_area)
{
    runtime host;
    scene view{300, 200};
    auto field = view.content_item()->add<TestType>();
    field->width = 100;
    CHECK(*field->focus_policy == focus_policy::tab_focus);
    CHECK(*field->active_focus_on_tab);
    const auto focused_by_click = [&](focus_policy policy, bool on_press) {
        field->focus = false;
        field->focus_policy = policy;
        field->active_focus_on_press = on_press;
        click(view, 20, 10);
        return *field->active_focus;
    };
    CHECK(focused_by_click(focus_policy::tab_focus, true));
    CHECK_FALSE(focused_by_click(focus_policy::tab_focus, false));
    CHECK(focused_by_click(focus_policy::click_focus, false));
    CHECK_FALSE(*field->active_focus_on_tab);
    CHECK(*field->focus_reason == focus_reason::mouse);
    CHECK(focused_by_click(focus_policy::strong_focus, false));
    CHECK(*field->active_focus_on_tab);
    CHECK(focused_by_click(focus_policy::no_focus, true));
    CHECK_FALSE(focused_by_click(focus_policy::no_focus, false));
}
