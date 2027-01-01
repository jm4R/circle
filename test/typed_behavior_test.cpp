#include <circle/animation_driver.hpp>
#include <circle/behavior.hpp>
#include <circle/color_animation.hpp>
#include <circle/controls/label.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/sequential_animation.hpp>

#include <catch2/catch.hpp>

#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>

using namespace circle;

namespace {

// A structure with its own interpolator, without operator==.
struct camera
{
    point position;
    float zoom{1};
    int layer{};
};

// A vector type that works through its operators.
struct vec2
{
    float x{}, y{};
    bool operator==(const vec2&) const = default;
    friend vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
    friend vec2 operator*(vec2 a, float b) { return {a.x * b, a.y * b}; }
};

} // namespace

template <>
struct circle::interpolator<camera>
{
    camera operator()(const camera& from, const camera& to,
                      float progress) const
    {
        return {interpolate(from.position, to.position, progress),
                interpolate(from.zoom, to.zoom, progress), to.layer};
    }
};

namespace {

template <typename T>
auto timed(int duration)
{
    auto result = make_ptr<typename behavior<T>::animation_type>();
    result->duration = duration;
    return result;
}

} // namespace

TEST_CASE("interpolate blends the built-in types")
{
    CHECK(interpolate(10.0f, 20.0f, 0.5f) == 15.0f);
    CHECK(interpolate(10.0, 20.0, 0.5f) == 15.0);
    CHECK(interpolate(0, 10, 0.565f) == 6);
    CHECK(interpolate(10, 0, 0.565f) == 4);
    CHECK(interpolate(-3, 3, 0.5f) == 0);
    CHECK(interpolate(point{0, 0}, point{100, 50}, 0.5f) == point{50, 25});
    CHECK(interpolate(size{0, 0}, size{10, 20}, 0.5f) == size{5, 10});
    CHECK(interpolate(rect{0, 0, 10, 10}, rect{10, 20, 30, 40}, 0.5f) ==
          rect{5, 10, 20, 25});
    CHECK(interpolate(color{0, 0, 0, 0}, color{255, 100, 0, 255}, 0.5f) ==
          color{128, 50, 0, 128});
    // Overshooting curves saturate instead of wrapping around.
    CHECK(interpolate(color{0, 0, 0}, color{255, 255, 255}, 1.2f) ==
          color{255, 255, 255});
    CHECK(interpolate<std::uint8_t>(20, 0, 1.5f) == 0);
    constexpr auto largest = std::numeric_limits<std::uint64_t>::max();
    CHECK(interpolate<std::uint64_t>(0, largest, 1.5f) == largest);
}

TEST_CASE("Behavior animates colors and follows a new target", "[behavior]")
{
    runtime host;
    auto panel = make_ptr<rectangle>();
    panel->color = color{255, 0, 0};
    auto& motion = panel->behavior_on(panel->color, timed<color>(100));
    static_assert(
        std::is_same_v<decltype(motion.animation()), color_animation&>);
    property<color> source{color{255, 0, 0}};
    panel->color = BIND_EQ(source);

    source = color{0, 0, 255};
    CHECK(panel->color == color{255, 0, 0});
    CHECK(motion.target_value() == color{0, 0, 255});
    host.advance(std::chrono::milliseconds{40});
    CHECK(panel->color == color{153, 0, 102});
    source = color{0, 255, 0};
    CHECK(panel->color == color{153, 0, 102});
    host.advance(std::chrono::milliseconds{50});
    CHECK(panel->color == color{77, 128, 51});
    host.advance(std::chrono::milliseconds{50});
    CHECK(panel->color == color{0, 255, 0});
    CHECK_FALSE(motion.running());

    source = color{0, 0, 0};
    motion.enabled = false;
    CHECK(panel->color == color{0, 0, 0});
}

TEST_CASE("Behavior animates a structure through its interpolator",
          "[behavior]")
{
    runtime host;
    object owner;
    property<camera> view;
    auto& motion = owner.behavior_on(view, timed<camera>(100));
    view = camera{{100, 50}, 3, 7};
    CHECK(view->position == point{0, 0});
    host.advance(std::chrono::milliseconds{50});
    CHECK(view->position == point{50, 25});
    CHECK(view->zoom == 2);
    CHECK(view->layer == 7);
    motion.detach();
    CHECK(view->position == point{100, 50});
    view = camera{};
    CHECK(view->position == point{0, 0});
}

TEST_CASE("Behavior animates vector types and integers", "[behavior]")
{
    runtime host;
    object owner;
    property<vec2> offset;
    property<int> level{0};
    owner.behavior_on(offset, timed<vec2>(100));
    owner.behavior_on(level, timed<int>(100));
    offset = vec2{10, 20};
    level = 10;
    host.advance(std::chrono::milliseconds{50});
    CHECK(offset == vec2{5, 10});
    CHECK(level == 5);
    host.advance(std::chrono::milliseconds{50});
    CHECK(offset == vec2{10, 20});
    CHECK(level == 10);
}

TEST_CASE("Typed Behavior survives reentrant changes", "[behavior]")
{
    runtime host;
    auto owner = std::make_unique<object>();
    auto target = std::make_unique<property<color>>(color{0, 0, 0});
    owner->behavior_on(*target, timed<color>(100));

    SECTION("the property dies first")
    {
        *target = color{100, 100, 100};
        target.reset();
        host.advance(std::chrono::milliseconds{200});
    }
    SECTION("a sample destroys the owner")
    {
        target->value_changed().connect([&] { owner.reset(); });
        *target = color{100, 100, 100};
        host.advance(std::chrono::milliseconds{50});
        CHECK_FALSE(owner);
        CHECK(*target == color{50, 50, 50});
        *target = color{1, 2, 3};
        CHECK(*target == color{1, 2, 3});
    }
    SECTION("a sample asks for another value")
    {
        bool asked = false;
        target->value_changed().connect([&] {
            if (!std::exchange(asked, true))
            {
                *target = color{0, 0, 0};
            }
        });
        *target = color{100, 100, 100};
        host.advance(std::chrono::milliseconds{50});
        host.advance(std::chrono::milliseconds{100});
        CHECK(*target == color{0, 0, 0});
    }
}

TEST_CASE("A Behavior rejects an animation already in use", "[behavior]")
{
    runtime host;
    object owner;
    property<color> value;
    property<color> other;
    CHECK_THROWS_AS(owner.behavior_on(value, make_ptr<color_animation>(other)),
                    std::logic_error);
    auto& motion = owner.behavior_on(value, timed<color>(100));
    CHECK_THROWS_AS(owner.behavior_on(value, timed<color>(100)),
                    std::logic_error);
    CHECK_THROWS_AS(motion.animation().set_target(other), std::logic_error);
}

TEST_CASE("property_animation runs alone and in groups")
{
    runtime host;
    property<point> position;
    sequential_animation steps;
    auto move = steps.add<property_animation<point>>(position);
    move->duration = 100;
    move->to = point{10, 20};
    auto back = steps.add<property_animation<point>>(position);
    back->duration = 100;
    back->from = point{50, 50};
    back->to = point{0, 0};
    steps.start();
    host.advance(std::chrono::milliseconds{50});
    CHECK(position == point{5, 10});
    host.advance(std::chrono::milliseconds{100});
    CHECK(position == point{25, 25});
    host.advance(std::chrono::milliseconds{100});
    CHECK(position == point{0, 0});

    property_animation<point> instant{position};
    instant.duration = 0;
    instant.to = point{3, 4};
    instant.start();
    CHECK(position == point{3, 4});
    CHECK_FALSE(instant.running);
}

TEST_CASE("An animated label color keeps following the theme", "[behavior]")
{
    runtime host;
    scene view{200, 100};
    auto title = view.content_item()->add<label>();
    title->behavior_on(title->color, timed<color>(100));
    const auto settle = [&] {
        host.advance(std::chrono::milliseconds{50});
        host.advance(std::chrono::milliseconds{100});
    };
    view.theme = dark_theme();
    CHECK(title->color == light_theme().foreground);
    settle();
    CHECK(title->color == dark_theme().foreground);
    view.theme = light_theme();
    settle();
    CHECK(title->color == light_theme().foreground);

    title->color = color{200, 0, 0};
    settle();
    view.theme = dark_theme();
    settle();
    CHECK(title->color == color{200, 0, 0});
}
