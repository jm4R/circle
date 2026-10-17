#include <circle/controls/button.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/slider.hpp>
#include <circle/image.hpp>
#include <circle/mouse_area.hpp>
#include <circle/read_only_property.hpp>

#include <catch2/catch.hpp>

#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

using namespace circle;

static_assert(sizeof(read_only_property<int>) == sizeof(void*));
static_assert(!std::is_assignable_v<read_only_property<int>&, int>);
static_assert(
    !std::is_assignable_v<read_only_property<int>&, read_only_property<int>>);
static_assert(
    !std::is_convertible_v<read_only_property<int>, const property<int>&>);
static_assert(
    !std::is_constructible_v<read_only_property<int>, property<int>&&>);

TEST_CASE("Read-only views preserve binding publication order",
          "[property][read-only]")
{
    property<int> writer{1};
    const read_only_property<int> view{writer};
    property<int> doubled{BIND((view, value), value * 2)};
    std::vector<int> changes;
    view.value_changing().connect([&](const auto& observed) {
        static_assert(std::is_same_v<std::decay_t<decltype(observed)>,
                                     read_only_property<int>>);
        changes.push_back(*observed);
    });
    view.value_changed().connect([&](const auto& observed) {
        REQUIRE(*doubled == *observed * 2);
        changes.push_back(*doubled);
    });
    writer = 3;
    REQUIRE(changes == std::vector<int>{3, 6});
    REQUIRE(view == 3);
    REQUIRE(3 == view);
    REQUIRE(view != 4);
}

TEST_CASE("Read-only connections subscribe immediately and retain arguments",
          "[property][read-only]")
{
    property<std::string> writer{"first"};
    read_only_property<std::string> view{writer};
    std::vector<std::string> values;
    auto callback = [](std::vector<std::string>* output, const auto& value) {
        output->push_back(value.get());
    };
    scoped_connection observation = view.connect(callback, &values);
    writer = "second";
    REQUIRE(view->size() == 6);
    REQUIRE(values == std::vector<std::string>{"first", "second"});
    observation.disconnect();
    writer = "third";
    REQUIRE(values.size() == 2);
}

TEST_CASE("Read-only bindings follow the writer after moving storage",
          "[property][read-only]")
{
    property<int> original{2};
    const read_only_property<int> view{original};
    property<int> destination{BIND_EQ(view)};
    property<int> moved{std::move(original)};
    moved = 7;
    REQUIRE(destination == 7);
}

TEST_CASE(
    "Read-only bindings survive writer destruction without dangling writes",
    "[property][read-only]")
{
    property<int> destination{0};
    auto writer = std::make_unique<property<int>>(4);
    int destructions = 0;
    {
        const read_only_property<int> view{*writer};
        view.before_destroyed() += [&](const auto& value) {
            REQUIRE(value == 4);
            ++destructions;
        };
        destination = BIND_EQ(view);
    }
    writer.reset();
    REQUIRE(destructions == 1);
    REQUIRE(destination == 4);
    destination = 9;
    REQUIRE(destination == 9);
}

static_assert(
    !std::is_assignable_v<decltype((std::declval<button&>().pressed)), bool>);
static_assert(
    !std::is_assignable_v<decltype((std::declval<button&>().hovered)), bool>);
static_assert(!std::is_assignable_v<
              decltype((std::declval<mouse_area&>().pressed)), bool>);
static_assert(!std::is_assignable_v<
              decltype((std::declval<image&>().source_width)), unit>);
static_assert(
    std::is_assignable_v<decltype((std::declval<slider&>().pressed)), bool>);
static_assert(std::is_assignable_v<
              decltype((std::declval<scroll_bar&>().pressed)), bool>);

TEST_CASE("An immediate read-only callback may destroy its writer",
          "[property][read-only]")
{
    auto writer = std::make_unique<property<int>>(1);
    const read_only_property<int> view{*writer};
    auto observation = view.connect([&] { writer.reset(); });
    REQUIRE_FALSE(writer);
    REQUIRE_FALSE(observation.active());
}

TEST_CASE("An immediate read-only callback may move its writer",
          "[property][read-only]")
{
    property<int> writer{1};
    const read_only_property<int> view{writer};
    std::optional<property<int>> moved;
    std::vector<int> values;
    scoped_connection observation = view.connect([&](const auto& value) {
        values.push_back(*value);
        if (!moved)
        {
            moved.emplace(std::move(writer));
        }
    });
    *moved = 3;
    REQUIRE(values == std::vector<int>{1, 3});
}

TEST_CASE(
    "Destroying a writer during read-only notification cancels later slots",
    "[property][read-only]")
{
    auto writer = std::make_unique<property<int>>(0);
    const read_only_property<int> view{*writer};
    bool late_callback = false;
    view.value_changed() += [&] { writer.reset(); };
    view.value_changed() += [&] { late_callback = true; };
    *writer = 1;
    REQUIRE_FALSE(writer);
    REQUIRE_FALSE(late_callback);
}
