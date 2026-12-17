#include <circle/controls/button.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/slider.hpp>
#include <circle/image.hpp>
#include <circle/mouse_area.hpp>
#include <circle/repeater.hpp>

#include <type_traits>
#include <utility>

using namespace circle;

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

static_assert(!std::is_assignable_v<decltype(combo_box::count)&, int>);
static_assert(!std::is_assignable_v<decltype(menu::count)&, int>);
static_assert(!std::is_assignable_v<decltype(repeater<int>::count)&, int>);
static_assert(!std::is_assignable_v<decltype(item::children_width)&, unit>);
static_assert(!std::is_assignable_v<decltype(item::children_height)&, unit>);
