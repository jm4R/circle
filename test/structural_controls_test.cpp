#include <circle/controls/group_box.hpp>
#include <circle/controls/separator.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("separator follows orientation and thickness")
{
    separator value;
    value.thickness = 3;
    REQUIRE(value.orientation == separator::horizontal);
    REQUIRE(value.implicit_height == 3.0f);
    REQUIRE_FALSE(value.is_mouse_target());

    value.orientation = separator::vertical;
    REQUIRE(value.implicit_width == 3.0f);
    REQUIRE(value.implicit_height == 1.0f);
}

TEST_CASE("group box exposes a laid out content item")
{
    group_box value;
    value.width = 300;
    value.height = 180;
    value.title = "Preferences";

    REQUIRE(value.content_item);
    REQUIRE(value.content_item->x > 0);
    REQUIRE(value.content_item->y > 0);
    REQUIRE(value.content_item->width < value.width);
    REQUIRE(value.content_item->height < value.height);
    REQUIRE_FALSE(value.is_mouse_target());

    auto child = make_ptr<item>();
    value.content_item->add(child);
    REQUIRE(child->parent == value.content_item.get());
}
#include <circle/controls/tool_tip.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

TEST_CASE("Attached ToolTip shares one popup per scene and observes timing")
{
    circle::runtime host_runtime;
    circle::scene view{200, 100};
    auto first = view.content_item->add<circle::item>();
    auto animated_child = first->add<circle::item>();
    auto second = view.content_item->add<circle::item>();
    auto& tip = first->attached<circle::tool_tip_attached>();
    tip.text = "First";
    tip.delay = 50;
    tip.timeout = 100;
    tip.visible = true;
    circle::tool_tip* shared = nullptr;
    for (auto child : view.overlay->children())
    {
        if (auto found = dynamic_cast<circle::tool_tip*>(child.get()))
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
        for (auto child : view.overlay->children())
        {
            if (auto found = dynamic_cast<circle::tool_tip*>(child.get()))
            {
                return *found;
            }
        }
        FAIL("no shared tool tip");
        throw;
    };
    auto place = [&](float x, float y) {
        auto owner = view.content_item->add<circle::item>();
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
    group_box value;
    value.title = "Box";
    const auto padding = light_theme().horizontal_padding;
    auto content = item::tracking_from(value.content_item.get())->add<item>();
    content->implicit_width = 300;
    content->implicit_height = 200;
    REQUIRE(*value.implicit_width == Approx(300 + 2 * padding));
    REQUIRE(*value.implicit_height > 200 + padding);

    content->implicit_width = 10;
    REQUIRE(*value.implicit_width == Approx(160));
}
