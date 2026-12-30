#include <circle/diagnostics.hpp>
#include <circle/item.hpp>

#include <catch2/catch.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace circle;

namespace {

class diagnostic_capture
{
public:
    diagnostic_capture()
        : previous_{set_diagnostic_handler(
              [this](const diagnostic& value) { messages.push_back(value); })}
    {
    }
    ~diagnostic_capture() { set_diagnostic_handler(std::move(previous_)); }

    std::vector<diagnostic> messages;

private:
    diagnostic_handler previous_;
};

} // namespace

TEST_CASE("Anchor contract violations are rejected with diagnostics")
{
    diagnostic_capture capture;
    auto parent = make_ptr<item>();
    parent->width = 200;
    auto child = parent->add<item>();
    auto stranger = make_ptr<item>();

    child->anchors.set_left(item_ptr{}, anchors::left);
    child->anchors.set_left(child, anchors::left);
    child->anchors.set_left(stranger, anchors::left);
    REQUIRE(capture.messages.size() == 3);
    REQUIRE(capture.messages[0].message == "Cannot anchor to a null item.");
    REQUIRE(capture.messages[1].message == "Cannot anchor item to self.");
    REQUIRE(capture.messages[2].message ==
            "Cannot anchor to an item that isn't a parent or sibling.");
    REQUIRE(capture.messages[2].category == diagnostic_category::anchors);

    child->width = 20;
    child->anchors.set_left(parent, anchors::left);
    child->anchors.set_right(parent, anchors::right);
    child->anchors.set_horizontal_center(parent, anchors::horizontal_center);
    REQUIRE(capture.messages.size() == 4);
    REQUIRE(capture.messages[3].message ==
            "Cannot specify left, right, and horizontalCenter anchors at "
            "the same time.");
    REQUIRE(*child->x == 0);
    REQUIRE(*child->width == 200);

    child->anchors.set_top(parent, anchors::top);
    child->anchors.set_vertical_center(parent, anchors::vertical_center);
    child->anchors.set_bottom(parent, anchors::bottom);
    REQUIRE(capture.messages.size() == 5);
}

TEST_CASE("Anchors report a target invalidated by reparenting once")
{
    diagnostic_capture capture;
    auto parent = make_ptr<item>();
    auto sibling = parent->add<item>();
    sibling->x = 30;
    auto anchored = parent->add<item>();
    anchored->anchors.set_left(sibling, anchors::right);
    REQUIRE(capture.messages.empty());

    auto other = make_ptr<item>();
    other->add(anchored);
    sibling->width = 10;
    sibling->width = 20;
    REQUIRE(capture.messages.size() == 1);
    REQUIRE(*anchored->x == 30);
}

TEST_CASE("Anchors leave geometry alone while their target is invalid")
{
    diagnostic_capture capture;
    auto root = make_ptr<item>();
    root->width = 300;
    root->height = 200;
    auto host = root->add<item>();
    host->x = 8;
    host->y = 20;
    host->width = 120;
    host->height = 60;
    auto dock = root->add<item>();
    dock->x = 150;
    auto filled = host->add<item>();
    filled->anchors.fill(host);
    filled->anchors.margins = -6;
    auto source = root->add<item>();
    source->x = 30;
    source->width = 40;
    auto stretched = root->add<item>();
    stretched->anchors.left_margin = 5;
    stretched->anchors.set_left(source, anchors::right);
    stretched->anchors.set_right(root, anchors::right);
    REQUIRE(*stretched->x == 75);
    REQUIRE(*stretched->width == 225);

    dock->add(filled);
    REQUIRE(*filled->x == -6);
    REQUIRE(*filled->y == -6);
    REQUIRE(*filled->width == 132);
    REQUIRE(*filled->height == 72);
    host->width = 50;
    REQUIRE(*filled->width == 132);

    dock->add(source);
    root->width = 250;
    REQUIRE(*stretched->x == 75);
    REQUIRE(*stretched->width == 225);
    REQUIRE(capture.messages.size() == 5);
}

TEST_CASE("Equality-guarded binding cycles settle on the assigned value")
{
    property<int> first{1};
    property<int> second{2};
    first = BIND_EQ(second);
    second = BIND_EQ(first);
    REQUIRE(*first == *second);

    first = 10;
    REQUIRE(*second == 10);
}

#if CIRCLE_BINDING_LOOP_CHECK
TEST_CASE("Diverging binding loops are reported and stopped")
{
    diagnostic_capture capture;
    auto root = make_ptr<item>();
    root->width = BIND((root->height, height), height + 1);
    root->height = BIND((root->width, width), width + 1);
    REQUIRE(capture.messages.size() == 1);
    REQUIRE(capture.messages[0].category == diagnostic_category::bindings);
    REQUIRE(capture.messages[0].message.find("diagnostics_test.cpp:") !=
            std::string::npos);
    REQUIRE(root->width.has_provider());

    root->width = 50;
    REQUIRE(*root->height == 51);
    REQUIRE(capture.messages.size() == 1);
}

TEST_CASE("A parent sized by its children reports a loop with a child sized by "
          "its parent")
{
    diagnostic_capture capture;
    auto root = make_ptr<item>();
    auto child = root->add<item>();
    root->width = BIND((root->children_width, width), width + 10);
    child->width = BIND_EQ(root->width);
    REQUIRE_FALSE(capture.messages.empty());
    for (const auto& message : capture.messages)
    {
        REQUIRE(message.category == diagnostic_category::bindings);
    }
}

#endif

TEST_CASE("Anchors refresh immediately when their owner is reparented")
{
    diagnostic_capture capture;
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    auto source = first->add<item>();
    source->x = 30;
    source->y = 20;
    source->width = 40;
    source->height = 30;
    auto anchored = first->add<item>();
    anchored->anchors.set_left(source, anchors::right);
    anchored->anchors.set_top(source, anchors::bottom);
    REQUIRE(*anchored->x == 70);
    REQUIRE(*anchored->y == 50);

    second->add(anchored);
    REQUIRE(capture.messages.size() == 2);
    REQUIRE(*anchored->x == 70);
    REQUIRE(*anchored->y == 50);
    source->x = 50;
    source->y = 40;
    REQUIRE(*anchored->x == 70);
    first->add(anchored);
    REQUIRE(*anchored->x == 90);
    REQUIRE(*anchored->y == 70);
    REQUIRE(capture.messages.size() == 2);
    second->add(anchored);
    REQUIRE(capture.messages.size() == 4);
}

TEST_CASE("Anchors refresh when an unchanged source is reparented")
{
    diagnostic_capture capture;
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    auto source = first->add<item>();
    source->x = 30;
    source->y = 20;
    source->width = 40;
    source->height = 30;
    auto anchored = first->add<item>();
    anchored->anchors.set_left(source, anchors::right);
    anchored->anchors.set_top(source, anchors::bottom);
    REQUIRE(capture.messages.empty());

    second->add(source);
    REQUIRE(*anchored->x == 70);
    REQUIRE(*anchored->y == 50);
    REQUIRE(capture.messages.size() == 2);
    source->x = 40;
    REQUIRE(*anchored->x == 70);
    first->add(source);
    REQUIRE(*anchored->x == 80);
    REQUIRE(*anchored->y == 50);
    REQUIRE(capture.messages.size() == 2);
}

TEST_CASE("Anchors refresh immediately when an observed child is detached")
{
    class detachable_item : public item
    {
    public:
        using item::detach_child;
    };
    diagnostic_capture capture;
    auto outer = make_ptr<item>();
    auto parent = outer->add<detachable_item>();
    parent->width = 200;
    parent->height = 100;
    auto child = make_ptr<item>();
    child->width = 20;
    child->height = 10;
    parent->add(child);
    child->anchors.center_in(parent);
    REQUIRE(*child->x == 90);
    REQUIRE(*child->y == 45);

    REQUIRE(parent->detach_child(child));
    REQUIRE(capture.messages.size() == 2);
    REQUIRE(*child->x == 90);
    REQUIRE(*child->y == 45);
    parent->width = 100;
    parent->add(child);
    REQUIRE(*child->x == 40);
    REQUIRE(*child->y == 45);
    REQUIRE(capture.messages.size() == 2);
}

TEST_CASE("An anchor cycle is reported instead of recursing forever")
{
    diagnostic_capture capture;
    auto parent = make_ptr<item>();
    auto first = parent->add<item>();
    auto second = parent->add<item>();
    first->width = second->width = 20;
    first->anchors.set_left(second, anchors::right);
    second->anchors.set_left(first, anchors::right);

    REQUIRE(std::isfinite(*first->x));
    REQUIRE(std::isfinite(*second->x));
    REQUIRE_FALSE(capture.messages.empty());
    REQUIRE(capture.messages.back().category == diagnostic_category::anchors);
    REQUIRE(capture.messages.back().message.find("anchor loop") !=
            std::string::npos);
}
