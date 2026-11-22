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
    REQUIRE(*shared->x == 20);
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
