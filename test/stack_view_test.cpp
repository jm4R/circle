#include <circle/controls/stack_view.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/transition.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("stack view has QML-shaped empty defaults")
{
    stack_view view;

    REQUIRE_FALSE(view.busy);
    REQUIRE_FALSE(*view.current_item);
    REQUIRE(view.depth == 0);
    REQUIRE(view.empty);
    REQUIRE(view.clip);
    REQUIRE(view.implicit_width == Approx(0));
    REQUIRE(view.implicit_height == Approx(0));
    REQUIRE_FALSE(view.is_mouse_target());
}

TEST_CASE("stack view accepts an initially owned page")
{
    auto page = make_ptr<rectangle>();
    item_ptr page_ref{page};

    stack_view view{std::move(page)};

    REQUIRE(view.depth == 1);
    REQUIRE_FALSE(view.empty);
    REQUIRE(*view.current_item == page_ref);
    REQUIRE(page_ref->parent == &view);
    REQUIRE(page_ref->visible);
}

TEST_CASE("stack view pushes owned pages and exposes only the top")
{
    stack_view view;
    view.width = 100;
    view.height = 80;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};

    REQUIRE(view.push(std::move(first)) == first_ref);
    REQUIRE(view.depth == 1);
    REQUIRE_FALSE(view.empty);
    REQUIRE(*view.current_item == first_ref);
    REQUIRE(first_ref->parent == &view);
    REQUIRE(first_ref->visible);
    REQUIRE(first_ref->width == Approx(100));
    REQUIRE(first_ref->height == Approx(80));

    REQUIRE(view.push(std::move(second)) == second_ref);
    REQUIRE(view.depth == 2);
    REQUIRE(*view.current_item == second_ref);
    REQUIRE_FALSE(first_ref->visible);
    REQUIRE(second_ref->visible);
    REQUIRE(view.get(0) == first_ref);
    REQUIRE(view.get(1) == second_ref);
    REQUIRE_FALSE(view.get(-1));
    REQUIRE_FALSE(view.get(2));
}

TEST_CASE("stack view pop returns ownership and keeps the first page")
{
    stack_view view;
    view.width = 100;
    view.height = 80;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view.push(std::move(first));
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};
    view.push(std::move(second));

    auto popped = view.pop();

    REQUIRE(popped);
    REQUIRE(popped.get() == second_ref.get());
    REQUIRE_FALSE(second_ref->parent);
    REQUIRE(second_ref->visible);
    REQUIRE(view.depth == 1);
    REQUIRE(*view.current_item == first_ref);
    REQUIRE(first_ref->visible);
    REQUIRE(view.children().size() == 1);

    view.width = 140;
    REQUIRE(first_ref->width == Approx(140));
    REQUIRE(second_ref->width == Approx(100));

    REQUIRE_FALSE(view.pop());
    REQUIRE(view.depth == 1);
}

TEST_CASE("stack view replace swaps only the current page")
{
    stack_view view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view.push(std::move(first));
    auto old = make_ptr<rectangle>();
    item_ptr old_ref{old};
    view.push(std::move(old));
    auto replacement = make_ptr<rectangle>();
    item_ptr replacement_ref{replacement};

    REQUIRE(view.replace(std::move(replacement)) == replacement_ref);

    REQUIRE_FALSE(old_ref);
    REQUIRE(view.depth == 2);
    REQUIRE(view.get(0) == first_ref);
    REQUIRE(*view.current_item == replacement_ref);
    REQUIRE_FALSE(first_ref->visible);
    REQUIRE(replacement_ref->visible);
    REQUIRE(view.children().size() == 2);
}

TEST_CASE("stack view clear destroys every owned page")
{
    stack_view view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view.push(std::move(first));
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};
    view.push(std::move(second));

    view.clear();

    REQUIRE_FALSE(first_ref);
    REQUIRE_FALSE(second_ref);
    REQUIRE_FALSE(*view.current_item);
    REQUIRE(view.depth == 0);
    REQUIRE(view.empty);
    REQUIRE(view.children().empty());
}

TEST_CASE("stack view supports typed native page construction")
{
    stack_view view;

    auto page = view.push<rectangle>();

    REQUIRE(page);
    REQUIRE(view.depth == 1);
    REQUIRE(*view.current_item == page);
    REQUIRE(dynamic_cast<const rectangle*>((*view.current_item).get()) !=
            nullptr);
}

TEST_CASE("stack view transfers focus between current pages")
{
    stack_view view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view.push(std::move(first));
    first_ref->focus = true;
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};

    view.push(std::move(second));
    REQUIRE_FALSE(first_ref->focus);
    REQUIRE(second_ref->focus);

    auto popped = view.pop();
    REQUIRE(popped);
    REQUIRE_FALSE(popped->focus);
    REQUIRE(first_ref->focus);
}

TEST_CASE("stack view runs push, pop and replace transitions")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item->add<stack_view>();
    stack->width = 200;
    stack->height = 100;
    auto slide_in = make_ptr<transition>();
    slide_in->animate(&item::x, 200, 0, 100);
    auto slide_out = make_ptr<transition>();
    slide_out->animate(&item::x, 0, -200, 100);
    stack->push_enter = slide_in;
    stack->push_exit = slide_out;
    stack->pop_exit = slide_in;
    stack->replace_exit = slide_out;

    auto first = stack->push<rectangle>();
    REQUIRE_FALSE(*stack->busy);
    auto second = stack->push<rectangle>();
    REQUIRE(*stack->busy);
    REQUIRE(*first->visible);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*second->x == Approx(100));
    REQUIRE(*first->x == Approx(-100));
    host.advance(std::chrono::milliseconds{50});
    REQUIRE_FALSE(*stack->busy);
    REQUIRE_FALSE(*first->visible);
    REQUIRE(*second->x == Approx(0));

    auto popped = stack->pop();
    REQUIRE(popped.get() == second.get());
    REQUIRE(popped->parent == stack.get());
    REQUIRE(*first->visible);
    REQUIRE(*stack->busy);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(popped->parent);
    REQUIRE_FALSE(*stack->busy);

    auto third = make_ptr<rectangle>();
    item_ptr replaced{first};
    stack->replace(std::move(third));
    REQUIRE(replaced);
    REQUIRE(*stack->busy);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(replaced);
    REQUIRE_FALSE(*stack->busy);

    // A new operation finishes transitions still running.
    stack->push<rectangle>();
    REQUIRE(*stack->busy);
    stack->push<rectangle>();
    REQUIRE(*stack->depth == 3);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(*stack->busy);
}

TEST_CASE("stack view completes exit after a popped target is destroyed",
          "[stack-view][lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item->add<stack_view>();
    stack->width = 200;
    stack->height = 100;
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, 1, 0, 100);
    stack->pop_exit = exit;
    auto first = stack->push<rectangle>();
    stack->push<rectangle>();

    auto popped = stack->pop();
    item_ptr target{popped};
    REQUIRE(stack->busy);
    REQUIRE(target->parent == stack.get());
    popped = nullptr;
    REQUIRE_FALSE(target);

    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(stack->busy);
    REQUIRE(stack->depth == 1);
    REQUIRE(*stack->current_item == first);
    REQUIRE(first->visible);
}

TEST_CASE("stack view interrupts exit after a popped target is destroyed",
          "[stack-view][lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item->add<stack_view>();
    stack->width = 200;
    stack->height = 100;
    auto exit = make_ptr<transition>();
    exit->animate(&item::opacity, 1, 0, 100);
    stack->pop_exit = exit;
    stack->push<rectangle>();
    stack->push<rectangle>();
    auto popped = stack->pop();
    popped = nullptr;

    SECTION("clear ends the orphaned transition")
    {
        stack->clear();
        REQUIRE(stack->empty);
        REQUIRE_FALSE(stack->busy);
    }
    SECTION("push ends the orphaned transition before adding a new page")
    {
        auto next = stack->push<rectangle>();
        REQUIRE(stack->depth == 2);
        REQUIRE(*stack->current_item == next);
        REQUIRE_FALSE(stack->busy);
    }
    host.advance(std::chrono::milliseconds{200});
    REQUIRE_FALSE(stack->busy);
}
