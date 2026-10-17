#include <circle/diagnostics.hpp>
#include <circle/item.hpp>

#include <catch2/catch.hpp>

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
    REQUIRE(*anchored->x == 0);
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
