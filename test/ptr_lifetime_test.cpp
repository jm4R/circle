#include "private/popup_panel.hpp"
#include <algorithm>
#include <catch2/catch.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/double_spin_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/menu_bar.hpp>
#include <circle/controls/menu_item.hpp>
#include <circle/controls/password_field.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/stack_view.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/item.hpp>
#include <circle/list_view.hpp>
#include <circle/loader.hpp>
#include <circle/pointer_handler.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <concepts>
#include <functional>
#include <stdexcept>
#include <utility>

using namespace circle;

static_assert(
    std::same_as<decltype(std::declval<item&>().parent()), const item_ptr&>);
static_assert(std::same_as<decltype(std::declval<pointer_handler&>().parent()),
                           const item_ptr&>);
static_assert(std::same_as<decltype(std::declval<item&>().children()),
                           const std::vector<item_ptr>&>);
static_assert(std::same_as<decltype(std::declval<scene&>().content_item()),
                           const ptr<scene_content_item>&>);
static_assert(std::same_as<decltype(std::declval<scene&>().overlay()),
                           const ptr<scene_content_item>&>);
static_assert(std::same_as<decltype(std::declval<tool_bar&>().content_item()),
                           const item_ptr&>);
static_assert(std::same_as<decltype(std::declval<group_box&>().content_item()),
                           const item_ptr&>);

TEST_CASE(
    "A parent reference follows reparenting while a binding keeps its source",
    "[ownership][ptr-lifetime]")
{
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    auto child = first->add<item>();
    const auto& parent = child->parent();
    parent->width = 100;
    child->width = BIND_EQ(child->parent()->width);
    property<bool> parent_visible = BIND((child->parent(), p), *p.visible);
    REQUIRE(*child->width == 100);
    REQUIRE(parent_visible.has_provider());

    second->add(child);
    REQUIRE(parent == second);
    REQUIRE(first->children().empty());
    REQUIRE(second->children().size() == 1);
    REQUIRE(second->children().front() == child);
    second->width = 200;
    REQUIRE(*child->width == 100);
    first->width = 150;
    REQUIRE(*child->width == 150);
    first.reset();
    REQUIRE(child);
    REQUIRE_FALSE(parent_visible.has_provider());
    REQUIRE_FALSE(child->width.has_provider());
    child->width = BIND_EQ(child->parent()->width);
    REQUIRE(*child->width == 200);
}

TEST_CASE("Replacing a same-type owning pointer invalidates observers before "
          "destruction",
          "[ownership][ptr-lifetime]")
{
    auto owner = make_ptr<int>(7);
    tracking_ptr<int> previous = owner;
    int notifications = 0, observed = 0;
    owner.before_destroyed() += [&] {
        ++notifications;
        observed = *owner;
    };
    auto next = make_ptr<int>(9);
    tracking_ptr<int> replacement = next;
    owner = std::move(next);
    CHECK_FALSE(previous);
    CHECK(notifications == 1);
    CHECK(observed == 7);
    CHECK_FALSE(next);
    CHECK(replacement);
    CHECK(*owner == 9);
    owner.reset();
    CHECK_FALSE(replacement);
}
TEST_CASE("Self-moving an owning pointer preserves its object and observers",
          "[ownership][ptr-lifetime]")
{
    auto owner = make_ptr<int>(7);
    tracking_ptr<int> previous = owner;
    int notifications = 0;
    owner.before_destroyed() += [&] { ++notifications; };
    auto* same = &owner;
    owner = std::move(*same);
    REQUIRE(owner);
    CHECK(previous);
    CHECK(*owner == 7);
    CHECK(notifications == 0);
    owner.reset();
    CHECK_FALSE(previous);
    CHECK(notifications == 1);
}
TEST_CASE(
    "Replacing a visual owning pointer removes the old child before polish",
    "[ownership][ptr-lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto owner = make_ptr<rectangle>();
    auto previous = object::tracking_from(owner.get());
    view.content_item()->add(previous);
    REQUIRE(view.content_item()->children().size() == 1);
    owner = make_ptr<rectangle>();
    REQUIRE_FALSE(previous);
    view.content_item()->add(object::tracking_from(owner.get()));
    view.content_item()->polish_tree();
    REQUIRE(view.content_item()->children().size() == 1);
    CHECK(view.content_item()->children().front().get() == owner.get());
}

TEST_CASE("A failed parent constructor detaches an externally owned child",
          "[ownership][ptr-lifetime]")
{
    struct failed_panel : item
    {
        explicit failed_panel(item_ptr child)
        {
            add(child);
            child->anchors.fill(tracking_from(this));
            throw std::runtime_error{"failed"};
        }
    };
    auto child = make_ptr<item>();
    REQUIRE_THROWS_AS(make_ptr<failed_panel>(child), std::runtime_error);
    REQUIRE_FALSE(child->parent());
    child->anchors.margins = 4;
    child->width = 50;
    CHECK(*child->width == 50);
    auto replacement = make_ptr<item>();
    replacement->add(child);
    replacement->width = 100;
    child->anchors.fill(replacement);
    CHECK(*child->width == 92);
    child.reset();
    replacement->polish_tree();
    CHECK(replacement->children().empty());
}

TEST_CASE("Owned children cannot notify a failed parent during teardown",
          "[ownership][ptr-lifetime]")
{
    struct failed_panel : item
    {
        failed_panel(int& changes, bool& saw_parent, int& notifications)
        {
            auto child = add<item>();
            auto self = tracking_from(this);
            child->anchors.fill(self);
            child.before_destroyed().connect(
                [self, &saw_parent] { saw_parent = bool(self); });
            self.before_destroyed().connect(
                [&notifications] { ++notifications; });
            children_changed.connect([&changes] { ++changes; });
            throw std::runtime_error{"failed"};
        }
    };
    int changes = 0, notifications = 0;
    bool saw_parent = true;
    SECTION("inline")
    {
        REQUIRE_THROWS_AS(
            (trackable<failed_panel>{changes, saw_parent, notifications}),
            std::runtime_error);
    }
    SECTION("heap")
    {
        REQUIRE_THROWS_AS(
            make_ptr<failed_panel>(changes, saw_parent, notifications),
            std::runtime_error);
    }
    CHECK_FALSE(saw_parent);
    CHECK(changes == 0);
    CHECK(notifications == 0);
}

TEST_CASE("Only the current attachment notifies the parent",
          "[ownership][ptr-lifetime]")
{
    struct parent_item : item
    {
        using item::detach_child;
    };
    auto first = make_ptr<parent_item>();
    auto second = make_ptr<item>();
    auto child = make_ptr<item>();
    first->add(child);
    SECTION("Return to the first parent")
    {
        second->add(child);
        first->add(child);
    }
    SECTION("Detach and reattach")
    {
        REQUIRE(first->detach_child(child));
        first->add(child);
    }

    int geometry = 0;
    int visibility = 0;
    int removals = 0;
    first->child_geometry_changed.connect([&] { ++geometry; });
    first->child_visibility_changed.connect([&] { ++visibility; });
    first->children_changed.connect([&] { ++removals; });
    child->x = 1;
    child->y = 2;
    child->width = 3;
    child->height = 4;
    child->visible = false;
    child.reset();
    CHECK(geometry == 4);
    CHECK(visibility == 1);
    CHECK(removals == 1);
    first->polish_tree();
    CHECK(first->children().empty());
}

TEST_CASE("A local child leaving scope updates its parent",
          "[ownership][ptr-lifetime]")
{
    auto parent = make_ptr<item>();
    int removals = 0;
    {
        trackable<rectangle> child;
        child->width = 42;
        parent->add(child);
        REQUIRE(*parent->children_width == 42);
        parent->children_changed.connect([&] { ++removals; });
    }
    CHECK(removals == 1);
    CHECK(*parent->children_width == 0);
    parent->polish_tree();
    CHECK(parent->children().empty());
}

TEST_CASE("A child can move during a geometry notification and outlive its new "
          "parent",
          "[ownership][ptr-lifetime]")
{
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    trackable<item> child;
    first->add(child);
    int changes = 0;
    first->child_geometry_changed.connect([&] {
        ++changes;
        second->add(child);
    });
    child->width = 15;
    REQUIRE(child->parent() == second.get());
    second.reset();
    REQUIRE_FALSE(child->parent());
    child->width = 20;
    CHECK(changes == 1);
    CHECK(*first->children_width == 0);
}

TEST_CASE("Anchors ignore geometry changes from a derived destructor",
          "[ownership][ptr-lifetime]")
{
    struct resizing_item : item
    {
        ~resizing_item() override
        {
            x = y = 1;
            width = height = 20;
        }
    };
    int notifications = 0;
    {
        trackable<resizing_item> child;
        child->anchors.horizontal_changed().connect([&] { ++notifications; });
        child->anchors.vertical_changed().connect([&] { ++notifications; });
    }
    CHECK(notifications == 0);
}

TEST_CASE("A failed MenuBar destroys its rows before its overlay menus",
          "[ownership][ptr-lifetime]")
{
    struct teardown
    {
        int changes = 0;
        int destroyed = 0;
        bool opened_on_overlay = false;
        bool saw_bar = false;
        bool menu_saw_row = false;
    } state;
    struct failed_bar : menu_bar
    {
        failed_bar(circle::scene& scene, teardown& state)
        {
            auto self = tracking_from(this);
            scene.content_item()->add(self);
            auto value = add_menu("File");
            auto row = item_at(0);
            row->activate_mnemonic();
            state.opened_on_overlay =
                value->visible &&
                std::ranges::any_of(
                    scene.overlay()->children(), [&](const auto& child) {
                        return detail::popup_in_overlay(child.get()) ==
                               value.get();
                    });
            children_changed.connect([&] { ++state.changes; });
            row.before_destroyed().connect([self, &state] {
                ++state.destroyed;
                state.saw_bar |= bool(self);
            });
            value.before_destroyed().connect([self, row, &state] {
                ++state.destroyed;
                state.saw_bar |= bool(self);
                state.menu_saw_row = bool(row);
            });
            throw std::runtime_error{"failed"};
        }
    };

    runtime host;
    scene view{120, 80};
    REQUIRE_THROWS_AS((trackable<failed_bar>{view, state}), std::runtime_error);
    REQUIRE(state.opened_on_overlay);
    CHECK(state.destroyed == 2);
    CHECK(state.changes == 0);
    CHECK_FALSE(state.saw_bar);
    CHECK_FALSE(state.menu_saw_row);
}

TEST_CASE("A failed Popup invalidates its handle before releasing the backdrop",
          "[ownership][ptr-lifetime]")
{
    struct failed_popup : popup
    {
        failed_popup(circle::scene& scene, int& destroyed, bool& saw_popup)
        {
            auto self = tracking_from(this);
            set_parent(scene.content_item());
            open();
            for (const auto& backdrop : scene.overlay()->children())
            {
                if (backdrop && !detail::popup_in_overlay(backdrop.get()))
                {
                    backdrop.before_destroyed().connect(
                        [self, &destroyed, &saw_popup] {
                            ++destroyed;
                            saw_popup = bool(self);
                        });
                }
            }
            throw std::runtime_error{"failed"};
        }
    };

    runtime host;
    scene view{120, 80};
    int destroyed = 0;
    bool saw_popup = false;
    REQUIRE_THROWS_AS((trackable<failed_popup>{view, destroyed, saw_popup}),
                      std::runtime_error);
    CHECK(destroyed == 1);
    CHECK_FALSE(saw_popup);
}

namespace {
item& visual_host(item& value)
{
    return value;
}
// The parts of a dialog are children of its panel.
item& visual_host(dialog& value)
{
    return *item_ptr{(*value.header)->parent()};
}
} // namespace

TEMPLATE_TEST_CASE(
    "Control parts see an expired parent after construction fails",
    "[ownership][ptr-lifetime]", group_box, tool_bar, spin_box, double_spin_box,
    password_field, scroll_area, tab_bar, loader, stack_view, dialog, menu_item)
{
    struct failed_control : TestType
    {
        failed_control(int& changes, int& destroyed, bool& saw_parent)
        {
            if constexpr (std::same_as<TestType, loader>)
            {
                this->template set_component<rectangle>();
            }
            if constexpr (std::same_as<TestType, stack_view>)
            {
                this->template push<rectangle>();
            }
            auto self = item::tracking_from(this);
            item& host = visual_host(*this);
            for (const auto& child : host.children())
            {
                child.before_destroyed().connect(
                    [self, &destroyed, &saw_parent] {
                        ++destroyed;
                        saw_parent |= bool(self);
                    });
            }
            host.children_changed.connect([&changes] { ++changes; });
            throw std::runtime_error{"failed"};
        }
    };
    int changes = 0, destroyed = 0;
    bool saw_parent = false;
    REQUIRE_THROWS_AS(
        (trackable<failed_control>{changes, destroyed, saw_parent}),
        std::runtime_error);
    CHECK(destroyed > 0);
    CHECK_FALSE(saw_parent);
    CHECK(changes == 0);
}

TEMPLATE_TEST_CASE("Reparenting a control part preserves its original owner",
                   "[ownership][ptr-lifetime]", group_box, tool_bar, spin_box,
                   double_spin_box, password_field, scroll_area, tab_bar)
{
    auto owner = make_ptr<TestType>();
    auto other = make_ptr<item>();
    REQUIRE_FALSE(owner->children().empty());
    auto parts = owner->children();
    for (auto& part : parts)
    {
        other->add(part);
        REQUIRE(part->parent() == other.get());
    }
    SECTION("Visual parent dies first")
    {
        other.reset();
        for (auto& part : parts)
        {
            REQUIRE(part);
            CHECK_FALSE(part->parent());
        }
    }
    SECTION("Control dies first")
    {
        owner.reset();
        for (auto& part : parts)
        {
            CHECK_FALSE(part);
        }
    }
}

namespace {
struct delegate_teardown
{
    int destroyed{};
    int changes{};
    bool saw_owner{};
    int index{-1};
    int data{-1};
};

struct observed_delegate : item
{
    property<int>* index{};
    property<int>* data{};
    delegate_teardown* state{};

    ~observed_delegate() override
    {
        if (state)
        {
            state->index = **index;
            state->data = **data;
        }
    }
};

template <typename View>
void observe_delegate(View& view, delegate_teardown& state)
{
    view.template set_delegate<observed_delegate>(
        [self = item::tracking_from(&view), &state](observed_delegate& child,
                                                    property<int>& index,
                                                    property<int>& data) {
            child.index = &index;
            child.data = &data;
            child.state = &state;
            item::tracking_from(&child).before_destroyed().connect(
                [self, &state] {
                    ++state.destroyed;
                    state.saw_owner |= bool(self);
                });
        });
}
} // namespace

TEST_CASE(
    "ListView invalidates its handle before releasing delegates and highlight",
    "[ptr-lifetime][list-view]")
{
    struct panel : list_view<int>
    {
        panel(trackable<vector_model<int>>& rows, delegate_teardown& state,
              bool fail)
        {
            width = height = 100;
            observe_delegate(*this, state);
            set_model(rows);
            auto highlight = set_highlight<item>();
            highlight.before_destroyed().connect(
                [self = tracking_from(this), &state] {
                    ++state.destroyed;
                    state.saw_owner |= bool(self);
                });
            children_changed.connect([&state] { ++state.changes; });
            if (fail)
            {
                throw std::runtime_error{"failed"};
            }
        }
    };
    trackable<vector_model<int>> rows{{42}};
    delegate_teardown state;
    SECTION("failed construction")
    {
        REQUIRE_THROWS_AS((trackable<panel>{rows, state, true}),
                          std::runtime_error);
    }
    SECTION("normal destruction")
    {
        trackable<panel> view{rows, state, false};
    }
    CHECK(state.destroyed == 2);
    CHECK_FALSE(state.saw_owner);
    CHECK(state.changes == 0);
    CHECK(state.index == 0);
    CHECK(state.data == 42);
}

TEST_CASE("Repeater invalidates its handle before removing delegates from a "
          "live target",
          "[ptr-lifetime][repeater]")
{
    struct panel : repeater<int>
    {
        panel(item_ptr target, trackable<vector_model<int>>& rows,
              delegate_teardown& state, bool fail)
        {
            set_target(target);
            observe_delegate(*this, state);
            set_model(rows);
            target->children_changed.connect([&state] { ++state.changes; });
            if (fail)
            {
                throw std::runtime_error{"failed"};
            }
        }
    };
    delegate_teardown state;
    auto target = make_ptr<item>();
    trackable<vector_model<int>> rows{{42}};
    SECTION("failed construction")
    {
        REQUIRE_THROWS_AS((trackable<panel>{target, rows, state, true}),
                          std::runtime_error);
    }
    SECTION("normal destruction")
    {
        trackable<panel> view{target, rows, state, false};
    }
    CHECK(state.destroyed == 1);
    CHECK_FALSE(state.saw_owner);
    CHECK(state.changes == 1);
    CHECK(state.index == 0);
    CHECK(state.data == 42);
    target->polish_tree();
    CHECK(target->children().empty());
}

TEST_CASE("A retired ListView delegate keeps its roles until destruction",
          "[ptr-lifetime][list-view]")
{
    trackable<vector_model<int>> rows{{42}};
    delegate_teardown state;
    auto view = make_ptr<list_view<int>>();
    view->width = view->height = 100;
    observe_delegate(*view, state);
    view->set_model(rows);
    item_ptr child = *view->current_item;
    REQUIRE(child);
    view->set_model(nullptr);
    REQUIRE(child);
    REQUIRE(state.destroyed == 0);
    SECTION("polish releases the delegate while the view is alive")
    {
        view->polish_tree();
        CHECK(state.saw_owner);
    }
    SECTION("the view is destroyed before polish")
    {
        view.reset();
        CHECK_FALSE(state.saw_owner);
    }
    CHECK_FALSE(child);
    CHECK(state.destroyed == 1);
    CHECK(state.index == -1);
    CHECK(state.data == 42);
}

TEST_CASE("A ListView delegate can reset the model from its destructor",
          "[ptr-lifetime][list-view]")
{
    struct resetting_delegate : item
    {
        std::function<void()> on_destroyed;

        ~resetting_delegate() override
        {
            if (on_destroyed)
            {
                on_destroyed();
            }
        }
    };

    trackable<vector_model<int>> rows{{1, 2, 3}};
    int resets = 0;
    auto view = make_ptr<list_view<int>>();
    view->width = view->height = 100;
    view->set_delegate<resetting_delegate>(
        [&](resetting_delegate& child, property<int>&, property<int>&) {
            child.on_destroyed = [&] {
                if (resets < 2)
                {
                    ++resets;
                    rows->clear();
                    rows->append(5);
                    rows->append(6);
                }
            };
        });
    view->set_model(rows);
    rows->clear();
    for (int frame = 0; frame < 4; ++frame)
    {
        view->polish_tree();
    }
    CHECK(resets == 2);
    CHECK(*view->count == 2);
    CHECK(*view->current_item);
    view.reset();
}

TEST_CASE("A ListView highlight can be replaced while the old one is destroyed",
          "[ptr-lifetime][list-view]")
{
    auto view = make_ptr<list_view<int>>();
    const item_ptr first = view->set_highlight<item>();
    int notifications = 0;
    first.before_destroyed().connect([&] {
        ++notifications;
        view->set_highlight<item>();
    });
    const item_ptr second = view->set_highlight<item>();
    CHECK(notifications == 1);
    CHECK_FALSE(first);
    REQUIRE(second);
    CHECK(*view->highlight_item == second);
    view->clear_highlight();
    CHECK_FALSE(second);
}
