#include <circle/flickable.hpp>

#include <circle/event.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_events.h>

using namespace circle;

namespace {

class test_flickable : public flickable
{
public:
    void press(float x, float y)
    {
        SDL_Event sev{};
        sev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        sev.button.button = SDL_BUTTON_LEFT;
        sev.button.x = x;
        sev.button.y = y;

        event ev{};
        ev.type = event_type::sdl;
        ev.sdl = &sev;
        on_event(ev);
    }

    void move(float x, float y)
    {
        SDL_Event sev{};
        sev.type = SDL_EVENT_MOUSE_MOTION;
        sev.motion.x = x;
        sev.motion.y = y;

        event ev{};
        ev.type = event_type::sdl;
        ev.sdl = &sev;
        on_event(ev);
    }

    void release()
    {
        SDL_Event sev{};
        sev.type = SDL_EVENT_MOUSE_BUTTON_UP;
        sev.button.button = SDL_BUTTON_LEFT;
        sev.button.x = 0.0f;
        sev.button.y = 0.0f;

        event ev{};
        ev.type = event_type::sdl;
        ev.sdl = &sev;
        on_event(ev);
    }

    void wheel(float x, float y)
    {
        SDL_Event sev{};
        sev.type = SDL_EVENT_MOUSE_WHEEL;
        sev.wheel.x = x;
        sev.wheel.y = y;

        event ev{};
        ev.type = event_type::sdl;
        ev.sdl = &sev;
        on_event(ev);
    }
};

ptr<test_flickable> make_view(unit w, unit h, unit cw, unit ch)
{
    auto f = make_ptr<test_flickable>();
    f->width = w;
    f->height = h;
    f->content_width = cw;
    f->content_height = ch;
    return f;
}

} // namespace

TEST_CASE("flickable drag pans both axes")
{
    auto f = make_view(100, 100, 300, 300);

    f->press(50.0f, 50.0f);
    f->move(30.0f, 30.0f);

    REQUIRE(f->content_x == 20);
    REQUIRE(f->content_y == 20);

    f->release();
    f->move(10.0f, 10.0f);

    REQUIRE(f->content_x == 20);
    REQUIRE(f->content_y == 20);
}

TEST_CASE("flickable drag clamps to content bounds")
{
    auto f = make_view(100, 100, 250, 250);

    f->press(200.0f, 200.0f);
    f->move(50.0f, 50.0f);

    REQUIRE(f->content_x == 150);
    REQUIRE(f->content_y == 150);

    f->move(500.0f, 500.0f);

    REQUIRE(f->content_x == 0);
    REQUIRE(f->content_y == 0);
}

TEST_CASE("flickable vertical wheel scrolls vertically")
{
    auto f = make_view(100, 100, 100, 300);

    f->wheel(0.0f, -1.0f);

    REQUIRE(f->content_x == 0);
    REQUIRE(f->content_y == 40);
}

TEST_CASE("flickable maps vertical wheel to horizontal when only horizontal "
          "scroll is possible")
{
    auto f = make_view(100, 100, 300, 100);

    f->wheel(0.0f, -1.0f);

    REQUIRE(f->content_x == 40);
    REQUIRE(f->content_y == 0);
}

namespace {
class hit_item : public item
{
public:
    bool is_mouse_target() const override { return true; }
};
} // namespace

TEST_CASE("find_mouse_target accounts for flickable content offset")
{
    auto f = make_view(100, 100, 300, 300);

    auto child = make_ptr<hit_item>();
    f->add(child);
    child->x = 150;
    child->y = 150;
    child->width = 20;
    child->height = 20;

    f->content_x = 140;
    f->content_y = 140;
    // child visually at (10,10)-(30,30) inside the flickable's viewport

    REQUIRE(f->find_mouse_target(20, 20) == child.get());
    // (80,80) misses the child but still hits the flickable itself, which
    // is always a mouse target so dragging works anywhere in its viewport.
    REQUIRE(f->find_mouse_target(80, 80) == f.get());
}

TEST_CASE("map_to_window accounts for flickable content offset")
{
    auto root = make_ptr<item>();
    auto f = make_ptr<flickable>();
    f->x = 10;
    f->y = 20;
    f->width = 100;
    f->height = 100;
    f->content_width = 300;
    f->content_height = 300;
    f->content_x = 100;
    f->content_y = 50;
    root->add(f);

    auto child = make_ptr<item>();
    child->x = 150;
    child->y = 90;
    f->add(child);

    const auto window_point = child->map_to_window(2, 3);
    REQUIRE(window_point.first == Approx(62.0f));
    REQUIRE(window_point.second == Approx(63.0f));
    const auto local_point = child->map_to_local(window_point.first,
                                                  window_point.second);
    REQUIRE(local_point.first == Approx(2.0f));
    REQUIRE(local_point.second == Approx(3.0f));
}
