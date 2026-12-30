#include <circle/controls/group_box.hpp>
#include <circle/controls/separator.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("separator follows orientation and thickness")
{
    trackable<separator> value;
    value->thickness = 3;
    REQUIRE(value->orientation == separator::horizontal);
    REQUIRE(value->implicit_height == 3.0f);
    REQUIRE_FALSE(value->is_mouse_target());

    value->orientation = separator::vertical;
    REQUIRE(value->implicit_width == 3.0f);
    REQUIRE(value->implicit_height == 1.0f);
}

TEST_CASE("group box exposes a laid out content item")
{
    trackable<group_box> value;
    value->width = 300;
    value->height = 180;
    value->title = "Preferences";

    REQUIRE(value->content_item());
    REQUIRE(value->content_item()->x > 0);
    REQUIRE(value->content_item()->y > 0);
    REQUIRE(value->content_item()->width < value->width);
    REQUIRE(value->content_item()->height < value->height);
    REQUIRE_FALSE(value->is_mouse_target());

    auto child = make_ptr<item>();
    value->content_item()->add(child);
    REQUIRE(child->parent() == value->content_item().get());
}
#include "private/popup_panel.hpp"
#include <circle/controls/tool_tip.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

TEST_CASE("Attached ToolTip shares one popup per scene and observes timing")
{
    circle::runtime host_runtime;
    circle::scene view{200, 100};
    auto first = view.content_item()->add<circle::item>();
    auto animated_child = first->add<circle::item>();
    auto second = view.content_item()->add<circle::item>();
    auto& tip = first->attached<circle::tool_tip_attached>();
    tip.text = "First";
    tip.delay = 50;
    tip.timeout = 100;
    tip.visible = true;
    circle::tool_tip* shared = nullptr;
    for (auto child : view.overlay()->children())
    {
        if (auto found = dynamic_cast<circle::tool_tip*>(
                circle::detail::popup_in_overlay(child.get())))
        {
            shared = found;
        }
    }
    REQUIRE(shared);
    REQUIRE_FALSE(shared->opened);
    host_runtime.advance(std::chrono::milliseconds{25});
    first->x = 20;
    animated_child->opacity = .5f;
    host_runtime.advance(std::chrono::milliseconds{25});
    REQUIRE(shared->opened);
    REQUIRE(*shared->x == std::max(6.f, 20 - *shared->width / 2));
    host_runtime.advance(std::chrono::milliseconds{50});
    animated_child->opacity = 1.f;
    REQUIRE(shared->opened);
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE_FALSE(tip.visible);
    auto& next = second->attached<circle::tool_tip_attached>();
    tip.show("First");
    next.show("Second");
    REQUIRE_FALSE(tip.visible);
    REQUIRE(shared->text == "Second");
}

TEST_CASE("Attached ToolTip is centered above its owner and flips below")
{
    circle::runtime host_runtime;
    circle::scene view{300, 200};
    auto shown_tip = [&](circle::item& owner) -> circle::tool_tip& {
        owner.attached<circle::tool_tip_attached>().show("Save (Ctrl+S)");
        for (auto child : view.overlay()->children())
        {
            if (auto found = dynamic_cast<circle::tool_tip*>(
                    circle::detail::popup_in_overlay(child.get())))
            {
                return *found;
            }
        }
        FAIL("no shared tool tip");
        throw;
    };
    auto place = [&](float x, float y) {
        auto owner = view.content_item()->add<circle::item>();
        owner->x = x;
        owner->y = y;
        owner->width = 80;
        owner->height = 25;
        return owner;
    };

    auto bottom = place(100, 150);
    auto& tip = shown_tip(*bottom);
    REQUIRE(tip.opened);
    REQUIRE(*tip.x == Approx(140 - *tip.width / 2));
    REQUIRE(*tip.y == Approx(150 - *tip.height - 3));

    auto top = place(10, 2);
    shown_tip(*top);
    REQUIRE(*tip.x == Approx(std::max(6.f, 50 - *tip.width / 2)));
    REQUIRE(*tip.y == Approx(2 + 25 + 3));

    auto right = place(250, 100);
    shown_tip(*right);
    REQUIRE(*tip.x == Approx(300 - 6 - *tip.width));
}

TEST_CASE("group box takes its implicit size from a single content child")
{
    trackable<group_box> value;
    value->title = "Box";
    const auto padding = light_theme().horizontal_padding;
    auto content = value->content_item()->add<item>();
    content->implicit_width = 300;
    content->implicit_height = 200;
    REQUIRE(*value->implicit_width == Approx(300 + 2 * padding));
    REQUIRE(*value->implicit_height > 200 + padding);
}

TEST_CASE("group box width follows narrow content and title without a floor")
{
    trackable<group_box> value;
    const auto padding = light_theme().horizontal_padding;
    auto content = value->content_item()->add<item>();
    content->implicit_width = 10;
    REQUIRE(*value->implicit_width == Approx(10 + 2 * padding));

    value->title = "Box";
    REQUIRE(*value->implicit_width > 10 + 2 * padding);
    REQUIRE(*value->implicit_width < 80);
}

TEST_CASE("group box height follows short content without a fixed floor")
{
    trackable<group_box> value;
    value->title = "Box";
    const auto palette = light_theme();
    const auto title_height =
        palette.small_control_height + palette.item_spacing / 2;
    auto content = value->content_item()->add<item>();
    content->implicit_height = 30;
    REQUIRE(*value->implicit_height ==
            Approx(title_height + 30 + palette.horizontal_padding));

    value->title = "";
    REQUIRE(*value->implicit_height ==
            Approx(30 + 2 * palette.horizontal_padding));
}

TEST_CASE("group box content starts below a title taller than the theme "
          "height")
{
    runtime host_runtime;
    scene view{400, 300};
    auto palette = light_theme();
    auto value = view.content_item()->add<group_box>();
    value->title = "Box";
    auto content = value->content_item()->add<item>();
    content->implicit_height = 30;
    const auto one_line = *value->implicit_height;
    REQUIRE(*value->content_item()->y ==
            Approx(palette.small_control_height + palette.item_spacing / 2));

    // Qt: topPadding = padding + label height + spacing.
    value->title = "Box\nsecond line";
    const auto two_lines = *value->implicit_height;
    REQUIRE(two_lines > one_line + 10);
    REQUIRE(*value->content_item()->y ==
            Approx(one_line - 30 - palette.horizontal_padding +
                   (two_lines - one_line)));

    value->title = "Box";
    palette.control_font_size = 48;
    view.theme = palette;
    REQUIRE(*value->implicit_height > one_line + 10);

    palette.control_font_size = light_theme().control_font_size;
    view.theme = palette;
    REQUIRE(*value->implicit_height == Approx(one_line));
}

namespace {
tool_tip* shared_tip(scene& view)
{
    for (auto child : view.overlay()->children())
    {
        if (auto found = dynamic_cast<tool_tip*>(
                circle::detail::popup_in_overlay(child.get())))
        {
            return found;
        }
    }
    return nullptr;
}
} // namespace

TEST_CASE("ToolTip show respects delay and preserves configured timeout")
{
    runtime host_runtime;
    scene view{400, 200};
    auto tip = view.content_item()->add<tool_tip>();
    tip->delay = 50;
    tip->timeout = 100;
    tip->show("Delayed");
    REQUIRE(tip->timeout == 100);
    REQUIRE_FALSE(tip->visible);
    host_runtime.advance(std::chrono::milliseconds{49});
    REQUIRE_FALSE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{1});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{99});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{1});
    REQUIRE_FALSE(tip->opened);

    tip->delay = -10;
    tip->show("Explicit timeout", 30);
    REQUIRE(tip->opened);
    REQUIRE(tip->timeout == 30);
    host_runtime.advance(std::chrono::milliseconds{30});
    REQUIRE_FALSE(tip->opened);
}

TEST_CASE("ToolTip timeout changes update an open deadline")
{
    runtime host_runtime;
    scene view{400, 200};
    auto tip = view.content_item()->add<tool_tip>();
    tip->show("Deadline", 100);
    host_runtime.advance(std::chrono::milliseconds{50});
    SECTION("Negative timeout cancels the deadline")
    {
        tip->timeout = -1;
        host_runtime.advance(std::chrono::milliseconds{200});
        REQUIRE(tip->opened);
    }
    SECTION("Zero timeout cancels the deadline like Qt")
    {
        tip->timeout = 0;
        host_runtime.advance(std::chrono::milliseconds{200});
        REQUIRE(tip->opened);
    }
    SECTION("A positive timeout starts a new deadline")
    {
        tip->timeout = 200;
        host_runtime.advance(std::chrono::milliseconds{199});
        REQUIRE(tip->opened);
        host_runtime.advance(std::chrono::milliseconds{1});
        REQUIRE_FALSE(tip->opened);
    }
}

TEST_CASE("Attached ToolTip text and delay changes preserve an open deadline")
{
    runtime host_runtime;
    scene view{400, 200};
    auto owner = view.content_item()->add<item>();
    owner->x = 150;
    owner->y = 100;
    owner->width = 100;
    owner->height = 30;
    auto& attached = owner->attached<tool_tip_attached>();
    attached.text = "Initial";
    attached.delay = 50;
    attached.timeout = 100;
    attached.visible = true;
    auto* tip = shared_tip(view);
    REQUIRE(tip);
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{40});
    attached.text = "Updated wider help";
    REQUIRE(tip->opened);
    REQUIRE(tip->text == "Updated wider help");
    REQUIRE(*tip->x == Approx(200 - *tip->width / 2));
    attached.delay = 200;
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{59});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{1});
    REQUIRE_FALSE(tip->opened);
    REQUIRE_FALSE(attached.visible);
}

TEST_CASE("Attached ToolTip show uses transient text and timeout overrides")
{
    runtime host_runtime;
    scene view{400, 200};
    auto owner = view.content_item()->add<item>();
    auto& attached = owner->attached<tool_tip_attached>();
    attached.text = "Configured";
    attached.timeout = 100;
    attached.show("One-shot");
    auto* tip = shared_tip(view);
    REQUIRE(tip);
    REQUIRE(tip->text == "One-shot");
    REQUIRE(tip->timeout == 100);
    REQUIRE(attached.text == "Configured");
    REQUIRE(attached.timeout == 100);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(tip->opened);
    attached.show("Short override", 30);
    REQUIRE(attached.timeout == 100);
    REQUIRE(attached.text == "Configured");
    REQUIRE(tip->timeout == 30);
    host_runtime.advance(std::chrono::milliseconds{30});
    REQUIRE_FALSE(tip->opened);
    attached.visible = true;
    REQUIRE(tip->text == "Configured");
    REQUIRE(tip->timeout == 100);
}

TEST_CASE(
    "Attached ToolTip visibility reflects the popup and keeps its binding")
{
    runtime host_runtime;
    scene view{400, 200};
    auto owner = view.content_item()->add<item>();
    auto& attached = owner->attached<tool_tip_attached>();
    property<bool> requested{false};
    attached.text = "Bound";
    attached.delay = 50;
    attached.timeout = 100;
    attached.visible = BIND_EQ(requested);
    requested = true;
    auto* tip = shared_tip(view);
    REQUIRE(tip);
    REQUIRE_FALSE(attached.visible);
    REQUIRE_FALSE(tip->visible);
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(attached.visible);
    REQUIRE(tip->visible);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(attached.visible);
    requested = false;
    requested = true;
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(attached.visible);
    requested = false;
    REQUIRE_FALSE(attached.visible);
    REQUIRE_FALSE(tip->visible);
    requested = true;
    requested = false;
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(attached.visible);
    REQUIRE_FALSE(tip->visible);
}

TEST_CASE("ToolTip timeout starts after its enter transition finishes")
{
    runtime host_runtime;
    scene view{400, 200};
    auto tip = view.content_item()->add<tool_tip>();
    auto enter = make_ptr<transition>();
    enter->animate(&item::opacity, 0, 1, 100);
    tip->enter = enter;
    tip->show("Animated", 50);
    REQUIRE(tip->visible);
    REQUIRE_FALSE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{99});
    REQUIRE(tip->visible);
    REQUIRE_FALSE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{1});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{49});
    REQUIRE(tip->opened);
    host_runtime.advance(std::chrono::milliseconds{1});
    REQUIRE_FALSE(tip->opened);
}

TEST_CASE("Attached ToolTip stays visible until its exit transition finishes")
{
    runtime host_runtime;
    scene view{400, 200};
    auto owner = view.content_item()->add<item>();
    auto& attached = owner->attached<tool_tip_attached>();
    attached.show("Leaving");
    auto* tip = shared_tip(view);
    REQUIRE(tip);
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, 1, 0, 100);
    tip->exit = exit;
    attached.hide();
    REQUIRE(tip->visible);
    REQUIRE(attached.visible);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(tip->visible);
    REQUIRE_FALSE(attached.visible);
}

TEST_CASE("Attached ToolTip transfers an open hint without a new delay")
{
    using namespace std::chrono_literals;
    runtime host_runtime;
    scene view{400, 200};
    auto first = view.content_item()->add<item>();
    auto second = view.content_item()->add<item>();
    auto& previous = first->attached<tool_tip_attached>();
    auto& next = second->attached<tool_tip_attached>();
    previous.text = "Rose";
    previous.delay = 50;
    next.text = "Flax";
    next.delay = 120;
    previous.visible = true;
    auto* tip = shared_tip(view);
    REQUIRE(tip);

    SECTION("The previous hint is already open")
    {
        host_runtime.advance(50ms);
        REQUIRE(tip->opened);
        bool hidden = false;
        const scoped_connection visibility_changes =
            tip->visible.value_changed().connect(
                [&](bool visible) { hidden |= !visible; });
        next.visible = true;
        REQUIRE(tip->opened);
        REQUIRE(next.visible);
        REQUIRE_FALSE(hidden);
    }

    SECTION("The previous hint was still waiting")
    {
        host_runtime.advance(20ms);
        next.visible = true;
        host_runtime.advance(119ms);
        REQUIRE_FALSE(tip->opened);
        REQUIRE_FALSE(next.visible);
        host_runtime.advance(1ms);
        REQUIRE(next.visible);
    }

    REQUIRE_FALSE(previous.visible);
    REQUIRE(tip->text == "Flax");
}

TEST_CASE("Attached ToolTip switches owners during its exit transition")
{
    runtime host_runtime;
    scene view{400, 200};
    auto first = view.content_item()->add<item>();
    auto second = view.content_item()->add<item>();
    auto& previous = first->attached<tool_tip_attached>();
    auto& next = second->attached<tool_tip_attached>();
    previous.show("Previous");
    auto* tip = shared_tip(view);
    REQUIRE(tip);
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, 1, 0, 100);
    tip->exit = exit;
    previous.hide();
    REQUIRE(tip->visible);
    next.show("Next");
    REQUIRE_FALSE(previous.visible);
    REQUIRE(next.visible);
    host_runtime.advance(std::chrono::milliseconds{150});
    REQUIRE(tip->visible);
    REQUIRE(next.visible);
    REQUIRE(tip->text == "Next");
}

TEST_CASE("ToolTip grows with the lines of its text")
{
    // Qt measures the implicit size of the tool tip's Text: its widest line
    // and every line of its height, plus the padding.
    circle::runtime host_runtime;
    circle::scene view{800, 600};
    auto tip = view.content_item()->add<circle::tool_tip>();
    tip->text = "B paints with the foreground color";
    const auto widest_line = *tip->implicit_width;
    const auto one_line = *tip->implicit_height;
    tip->text = "Brush\nB paints with the foreground color";
    const auto two_lines = *tip->implicit_height;
    tip->text = "Brush\nB paints with the foreground color\nShift+drag";
    const auto three_lines = *tip->implicit_height;

    REQUIRE(*tip->implicit_width == widest_line);
    REQUIRE(two_lines > one_line);
    REQUIRE(three_lines - two_lines == Approx(two_lines - one_line));
}
