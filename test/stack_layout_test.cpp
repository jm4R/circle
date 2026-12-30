#include <catch2/catch.hpp>
#include <circle/stack_layout.hpp>

using namespace circle;

TEST_CASE("StackLayout selects one page and sizes to the largest hints")
{
    trackable<stack_layout> stack;
    REQUIRE(stack->current_index == -1);
    auto first = stack->add<item>();
    auto second = stack->add<item>();
    first->implicit_width = 100;
    second->implicit_height = 70;
    stack->polish_tree();
    REQUIRE(stack->count == 2);
    REQUIRE(stack->current_index == 0);
    REQUIRE(first->visible);
    REQUIRE_FALSE(second->visible);
    REQUIRE(first->width == 100);
    REQUIRE(first->height == 70);
    stack->width = 200;
    second->layout().maximum_width = 130;
    property<int> selection{1};
    stack->current_index = BIND_EQ(selection);
    stack->polish_tree();
    REQUIRE_FALSE(first->visible);
    REQUIRE(second->visible);
    REQUIRE(second->width == 130);
    first->implicit_width = 170;
    stack->polish_tree();
    REQUIRE(stack->implicit_width == 170);
    selection = 0;
    stack->polish_tree();
    REQUIRE(first->visible);
    REQUIRE(first->width == 200);
}

TEST_CASE("StackLayout preserves the current page when siblings change")
{
    trackable<stack_layout> stack;
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    stack->add(first);
    stack->add(second);
    stack->current_index = 1;
    auto inserted = make_ptr<item>();
    stack->insert(inserted, 0);
    REQUIRE(stack->current_index == 2);
    REQUIRE(second->visible);
    inserted.reset();
    REQUIRE(stack->current_index == 1);
    REQUIRE(stack->count == 2);
    second.reset();
    REQUIRE(stack->current_index == 0);
    REQUIRE(first->visible);
    first.reset();
    REQUIRE(stack->count == 0);
    REQUIRE(stack->current_index == -1);
}

TEST_CASE("StackLayout respects an explicit binding to no selection")
{
    property<int> selection{-1};
    trackable<stack_layout> stack;
    stack->current_index = BIND_EQ(selection);
    auto page = stack->add<item>();
    REQUIRE_FALSE(page->visible);
    selection = 0;
    REQUIRE(page->visible);
}
