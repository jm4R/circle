#include <circle/controls/button.hpp>
#include <circle/controls/stack_view.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/tap_handler.hpp>
#include <circle/transition.hpp>

#include <catch2/catch.hpp>
#include <stdexcept>

using namespace circle;

TEST_CASE("stack view has QML-shaped empty defaults")
{
    trackable<stack_view> view;

    REQUIRE_FALSE(view->busy);
    REQUIRE_FALSE(*view->current_item);
    REQUIRE(view->depth == 0);
    REQUIRE(view->empty);
    REQUIRE_FALSE(view->clip);
    REQUIRE(view->implicit_width == Approx(0));
    REQUIRE(view->implicit_height == Approx(0));
    REQUIRE_FALSE(view->is_mouse_target());
}

TEST_CASE("stack view keeps a zero implicit size in a themed scene")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item()->add<stack_view>();
    stack->push<rectangle>()->implicit_height = 300;

    REQUIRE(stack->implicit_width == Approx(0));
    REQUIRE(stack->implicit_height == Approx(0));

    auto palette = light_theme();
    palette.control_height = 48;
    view.theme = palette;

    REQUIRE(stack->implicit_width == Approx(0));
    REQUIRE(stack->implicit_height == Approx(0));
}

TEST_CASE("stack view accepts an initially owned page")
{
    auto page = make_ptr<rectangle>();
    item_ptr page_ref{page};

    trackable<stack_view> view{std::move(page)};

    REQUIRE(view->depth == 1);
    REQUIRE_FALSE(view->empty);
    REQUIRE(*view->current_item == page_ref);
    REQUIRE(page_ref->parent() == view.get());
    REQUIRE(page_ref->visible);
}

TEST_CASE("stack view pushes owned pages and exposes only the top")
{
    trackable<stack_view> view;
    view->width = 100;
    view->height = 80;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};

    REQUIRE(view->push(std::move(first)) == first_ref);
    REQUIRE(view->depth == 1);
    REQUIRE_FALSE(view->empty);
    REQUIRE(*view->current_item == first_ref);
    REQUIRE(first_ref->parent() == view.get());
    REQUIRE(first_ref->visible);
    REQUIRE(first_ref->width == Approx(100));
    REQUIRE(first_ref->height == Approx(80));

    REQUIRE(view->push(std::move(second)) == second_ref);
    REQUIRE(view->depth == 2);
    REQUIRE(*view->current_item == second_ref);
    REQUIRE_FALSE(first_ref->visible);
    REQUIRE(second_ref->visible);
    REQUIRE(view->get(0) == first_ref);
    REQUIRE(view->get(1) == second_ref);
    REQUIRE_FALSE(view->get(-1));
    REQUIRE_FALSE(view->get(2));
}

TEST_CASE("stack view pop returns ownership and keeps the first page")
{
    trackable<stack_view> view;
    view->width = 100;
    view->height = 80;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view->push(std::move(first));
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};
    view->push(std::move(second));

    auto popped = view->pop();

    REQUIRE(popped);
    REQUIRE(popped.get() == second_ref.get());
    REQUIRE_FALSE(second_ref->parent());
    REQUIRE(second_ref->visible);
    REQUIRE(view->depth == 1);
    REQUIRE(*view->current_item == first_ref);
    REQUIRE(first_ref->visible);
    REQUIRE(view->children().size() == 1);

    view->width = 140;
    REQUIRE(first_ref->width == Approx(140));
    REQUIRE(second_ref->width == Approx(100));

    REQUIRE_FALSE(view->pop());
    REQUIRE(view->depth == 1);
}

TEST_CASE("stack view replace swaps only the current page")
{
    trackable<stack_view> view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view->push(std::move(first));
    auto old = make_ptr<rectangle>();
    item_ptr old_ref{old};
    view->push(std::move(old));
    auto replacement = make_ptr<rectangle>();
    item_ptr replacement_ref{replacement};

    REQUIRE(view->replace(std::move(replacement)) == replacement_ref);

    REQUIRE_FALSE(old_ref);
    REQUIRE(view->depth == 2);
    REQUIRE(view->get(0) == first_ref);
    REQUIRE(*view->current_item == replacement_ref);
    REQUIRE_FALSE(first_ref->visible);
    REQUIRE(replacement_ref->visible);
    REQUIRE(view->children().size() == 2);
}

TEST_CASE("stack view clear destroys every owned page")
{
    trackable<stack_view> view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view->push(std::move(first));
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};
    view->push(std::move(second));

    view->clear();

    REQUIRE_FALSE(first_ref);
    REQUIRE_FALSE(second_ref);
    REQUIRE_FALSE(*view->current_item);
    REQUIRE(view->depth == 0);
    REQUIRE(view->empty);
    REQUIRE(view->children().empty());
}

TEST_CASE("stack view supports typed native page construction")
{
    trackable<stack_view> view;

    auto page = view->push<rectangle>();

    REQUIRE(page);
    REQUIRE(view->depth == 1);
    REQUIRE(*view->current_item == page);
    REQUIRE(dynamic_cast<const rectangle*>((*view->current_item).get()) !=
            nullptr);
}

TEST_CASE("stack view transfers focus between current pages")
{
    trackable<stack_view> view;
    auto first = make_ptr<rectangle>();
    item_ptr first_ref{first};
    view->push(std::move(first));
    first_ref->focus = true;
    auto second = make_ptr<rectangle>();
    item_ptr second_ref{second};

    view->push(std::move(second));
    REQUIRE_FALSE(first_ref->focus);
    REQUIRE(second_ref->focus);

    auto popped = view->pop();
    REQUIRE(popped);
    REQUIRE_FALSE(popped->focus);
    REQUIRE(first_ref->focus);
}

TEST_CASE("stack view runs push, pop and replace transitions")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item()->add<stack_view>();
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
    REQUIRE(popped->parent() == stack.get());
    REQUIRE(*first->visible);
    REQUIRE(*stack->busy);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(popped->parent());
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

TEST_CASE("A failed StackView releases a page mid-replace after invalidation",
          "[ownership][ptr-lifetime]")
{
    struct failed_stack : stack_view
    {
        failed_stack(circle::scene& scene, bool& started, int& destroyed,
                     bool& saw_stack)
        {
            auto self = tracking_from(this);
            scene.content_item()->add(self);
            auto page = push<rectangle>();
            page.before_destroyed().connect([self, &destroyed, &saw_stack] {
                ++destroyed;
                saw_stack = bool(self);
            });
            auto slide_out = add<transition>();
            slide_out->animate(&item::x, 0, -120, 100);
            replace_exit = slide_out;
            replace(make_ptr<rectangle>());
            started = *busy;
            throw std::runtime_error{"failed"};
        }
    };

    runtime host;
    scene view{120, 80};
    bool started = false, saw_stack = false;
    int destroyed = 0;
    REQUIRE_THROWS_AS(
        (trackable<failed_stack>{view, started, destroyed, saw_stack}),
        std::runtime_error);
    REQUIRE(started);
    CHECK(destroyed == 1);
    CHECK_FALSE(saw_stack);
    host.advance(std::chrono::milliseconds{100});
}

TEST_CASE("stack view stops resizing a page once it leaves the stack")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item()->add<stack_view>();
    stack->width = 200;
    stack->height = 100;
    auto exit = make_ptr<transition>();
    exit->animate(&item::x, 0, 200, 100);
    stack->pop_exit = exit;
    stack->replace_exit = exit;
    auto first = stack->push<rectangle>();
    auto second = stack->push<rectangle>();

    // As in QQuickStackView::geometryChange, only pages still on the stack
    // follow the view size; an exiting page keeps its size.
    auto popped = stack->pop();
    REQUIRE(*stack->busy);
    stack->width = 120;
    stack->height = 80;
    REQUIRE(*first->width == Approx(120));
    REQUIRE(*first->height == Approx(80));
    REQUIRE(*popped->width == Approx(200));
    REQUIRE(*popped->height == Approx(100));
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(*stack->busy);

    item_ptr replaced{first};
    stack->replace(make_ptr<rectangle>());
    stack->width = 160;
    REQUIRE(*stack->current_item->get()->width == Approx(160));
    REQUIRE(*replaced->width == Approx(120));
    host.advance(std::chrono::milliseconds{100});

    // A page pushed again follows the view.
    stack->push(std::move(popped));
    REQUIRE(*second->width == Approx(160));
    stack->width = 140;
    REQUIRE(*second->width == Approx(140));
}

TEST_CASE("stack view completes exit after a popped target is destroyed",
          "[stack-view][lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item()->add<stack_view>();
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
    REQUIRE(target->parent() == stack.get());
    popped = nullptr;
    REQUIRE_FALSE(target);

    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(stack->busy);
    REQUIRE(stack->depth == 1);
    REQUIRE(*stack->current_item == first);
    REQUIRE(first->visible);
}

TEST_CASE("StackView blocks new pointer input during transitions")
{
    runtime host;
    scene view{380, 160};
    auto stack = view.content_item()->add<stack_view>();
    stack->width = 380;
    stack->height = 160;
    auto enter = make_ptr<transition>();
    auto exit = make_ptr<transition>();
    enter->animate(&item::x, 160, 0, 100);
    exit->animate(&item::opacity, 1, 0, 100);
    stack->push_enter = enter;
    stack->push_exit = exit;

    auto first = stack->push<rectangle>();
    auto outgoing = first->add<button>();
    auto launch = first->add<mouse_area>();
    launch->width = launch->height = 50;
    launch->y = 70;
    auto page = make_ptr<rectangle>();
    auto incoming = page->add<button>();
    auto tap = incoming->add<tap_handler>();
    outgoing->width = incoming->width = 95;
    int releases = 0, old_clicks = 0, new_clicks = 0, taps = 0;
    outgoing->clicked += [&] { ++old_clicks; };
    incoming->clicked += [&] { ++new_clicks; };
    tap->tapped += [&](const handler_point&, mouse_button) { ++taps; };
    launch->pressed_changed +=
        [&](mouse_event&) { stack->push(std::move(page)); };
    launch->released += [&](mouse_event&) { ++releases; };

    const auto send = [&](pointer_event_type type, point position) {
        pointer_event ev;
        ev.type = type;
        ev.position = position;
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                       : mouse_buttons::none;
        view.send_pointer_event(ev);
    };
    const auto click = [&](point position) {
        send(pointer_event_type::press, position);
        send(pointer_event_type::release, position);
    };

    click({25, 90});
    REQUIRE(stack->busy);
    REQUIRE(first->visible);
    REQUIRE(releases == 1);
    click({45, 16});
    click({205, 16});
    REQUIRE(old_clicks == 0);
    REQUIRE(new_clicks == 0);
    REQUIRE(taps == 0);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(stack->busy);
    click({45, 16});
    REQUIRE(new_clicks == 1);
    REQUIRE(taps == 1);
}

TEST_CASE("stack view interrupts exit after a popped target is destroyed",
          "[stack-view][lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto stack = view.content_item()->add<stack_view>();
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
