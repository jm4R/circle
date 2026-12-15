#include <circle/controls/button.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/slider.hpp>
#include <circle/image.hpp>
#include <circle/mouse_area.hpp>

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
