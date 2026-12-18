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
#include <circle/loader.hpp>
#include <circle/pointer_handler.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <concepts>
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
            state.opened_on_overlay = value->parent() == scene.overlay().get();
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
            scene.content_item()->add(self);
            open();
            for (const auto& backdrop : scene.overlay()->children())
            {
                if (backdrop && backdrop.get() != this)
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

TEMPLATE_TEST_CASE(
    "Control parts see an expired parent after construction fails",
    "[ownership][ptr-lifetime]", group_box, tool_bar, spin_box, double_spin_box,
    combo_box, password_field, scroll_area, tab_bar, loader, stack_view, dialog,
    menu_item)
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
            for (const auto& child : this->children())
            {
                child.before_destroyed().connect(
                    [self, &destroyed, &saw_parent] {
                        ++destroyed;
                        saw_parent |= bool(self);
                    });
            }
            this->children_changed.connect([&changes] { ++changes; });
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
                   double_spin_box, combo_box, password_field, scroll_area,
                   tab_bar)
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
