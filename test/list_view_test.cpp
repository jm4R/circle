#include <circle/event.hpp>
#include <circle/item.hpp>
#include <circle/list_model.hpp>
#include <circle/list_view.hpp>
#include <circle/runtime.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <vector>

using namespace circle;

TEST_CASE("ListView recycles delegates without detaching presentation bindings")
{
    runtime host_runtime;
    property<unit> opacity{.75f}, scale{1.25f};
    trackable<vector_model<int>> model{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};
    auto view = make_ptr<list_view<int>>();
    view->width = view->height = 100;
    view->set_delegate<item>(
        [&](item& delegate, property<int>&, property<int>&) {
            delegate.opacity = BIND_EQ(opacity);
            delegate.scale = BIND_EQ(scale);
        });
    view->set_model(model);
    auto transition = make_ptr<circle::transition>();
    SECTION("ordinary scrolling") {}
    SECTION("scrolling interrupts an add transition")
    {
        transition->animate(&item::opacity, 0, {}, 100);
        transition->animate(&item::scale, .5f, {}, 100);
        view->add_transition = transition;
        model->insert(0, 12);
        host_runtime.advance(std::chrono::milliseconds{50});
    }
    view->content_y = 240;
    opacity = .4f;
    scale = 2.f;
    for (auto child : view->children())
    {
        if (child->visible)
        {
            REQUIRE(*child->opacity == Approx(.4f));
            REQUIRE(*child->scale == Approx(2.f));
        }
    }
}

TEST_CASE(
    "ListView retargets active transitions when its cell geometry changes")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{1, 2, 3}};
    auto view = make_ptr<list_view<int>>();
    view->width = 100;
    view->height = 300;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    auto original = view->children().front();
    auto transition = make_ptr<circle::transition>();
    transition->animate(&item::y, {}, {}, 100);
    view->displaced = transition;
    model->insert(0, 10);
    host_runtime.advance(std::chrono::milliseconds{50});
    view->width = 150;
    view->cell_size = 60;
    REQUIRE(*original->width == 150);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE(*original->y == Approx(60));
}

TEST_CASE("ListView add and displaced transitions preserve delegate identity")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{1, 2, 3}};
    trackable<list_view<int>> view;
    view->width = 100;
    view->height = 200;
    view->cell_size = 40;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    auto original = view->children().front();
    auto move = make_ptr<transition>();
    move->animate(&item::y, {}, {}, 100);
    auto add = make_ptr<transition>();
    add->animate(&item::opacity, 0, 1, 100);
    view->displaced = move;
    view->add_transition = add;
    model->insert(0, 10);
    REQUIRE(*original->y == Approx(0));
    item_ptr inserted;
    for (auto child : view->children())
    {
        if (child && child != original && *child->opacity == 0)
        {
            inserted = child;
        }
    }
    REQUIRE(inserted);
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(*original->y == Approx(20));
    REQUIRE(*inserted->opacity == Approx(.5));
    host_runtime.advance(std::chrono::milliseconds{50});
    REQUIRE(*original->y == Approx(40));
    model->remove(0);
    host_runtime.advance(std::chrono::milliseconds{100});
    REQUIRE(*original->y == Approx(0));
}

namespace {

// on_event() is protected, so reach it through a subclass.
class test_list_view : public list_view<int>
{
public:
    void send_wheel(float x, float y)
    {
        event ev;
        ev.type = event_type::wheel;
        ev.wheel.angle_delta = {x, y};
        on_event(ev);
    }
};

ptr<list_view<int>> make_view(tracking_ptr<list_model<int>> model, unit w,
                              unit h, unit cell)
{
    auto lv = make_ptr<list_view<int>>();
    lv->width = w;
    lv->height = h;
    lv->cell_size = cell;
    lv->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    lv->set_model(model);
    lv->ensure_polished();
    return lv;
}

// Recycling reuses instances out of order, so compare against sorted values.
std::vector<unit> visible_coords(item& view, bool vertical)
{
    std::vector<unit> coords;
    for (const auto& c : view.children())
    {
        if (c && c->visible)
        {
            coords.push_back(vertical ? *c->y : *c->x);
        }
    }
    std::sort(coords.begin(), coords.end());
    return coords;
}

} // namespace

TEST_CASE("vertical list_view scrolls along y")
{
    trackable<vector_model<int>> model;
    for (int i = 0; i < 10; ++i)
    {
        model->append(i);
    }

    auto lv = make_view(model, 200, 100, 40);

    SECTION("only the scrolling axis gets a content size")
    {
        REQUIRE(lv->count == 10);
        REQUIRE(lv->content_height == 400);
        REQUIRE(lv->content_width == 0);
    }

    SECTION("cells are placed down the y axis and stretched to the width")
    {
        REQUIRE(visible_coords(*lv, true) == std::vector<unit>{0, 40, 80});
        REQUIRE(lv->children().front()->width == 200);
    }

    SECTION("scrolling recycles the same instances")
    {
        const auto created = lv->children().size();

        lv->content_y = 200;
        lv->ensure_polished();

        REQUIRE(visible_coords(*lv, true) == std::vector<unit>{200, 240, 280});
        REQUIRE(lv->children().size() == created);
    }
}

TEST_CASE("horizontal list_view scrolls along x")
{
    trackable<vector_model<int>> model;
    for (int i = 0; i < 10; ++i)
    {
        model->append(i);
    }

    auto lv = make_ptr<test_list_view>();
    lv->orientation = list_view_base::horizontal;
    lv->width = 100;
    lv->height = 50;
    lv->cell_size = 40;
    lv->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    lv->set_model(model);
    lv->ensure_polished();

    SECTION("content size lands on the horizontal axis")
    {
        REQUIRE(lv->content_width == 400);
        REQUIRE(lv->content_height == 0);
    }

    SECTION("cells are placed across the x axis and stretched to the height")
    {
        REQUIRE(visible_coords(*lv, false) == std::vector<unit>{0, 40, 80});
        REQUIRE(lv->children().front()->height == 50);
    }

    SECTION("scrolling uses content_x")
    {
        lv->content_x = 200;
        lv->ensure_polished();

        REQUIRE(visible_coords(*lv, false) == std::vector<unit>{200, 240, 280});
    }

    SECTION("a plain vertical wheel drives the horizontal axis")
    {
        lv->send_wheel(0.0f, -1.0f);
        lv->ensure_polished();

        REQUIRE(lv->content_x == 40);
        REQUIRE(lv->content_y == 0);
        REQUIRE(visible_coords(*lv, false) == std::vector<unit>{40, 80, 120});
    }
}

TEST_CASE("switching orientation rebuilds cells without stale coordinates")
{
    trackable<vector_model<int>> model;
    for (int i = 0; i < 10; ++i)
    {
        model->append(i);
    }

    auto lv = make_view(model, 100, 100, 40);
    REQUIRE(visible_coords(*lv, true) == std::vector<unit>{0, 40, 80});

    lv->orientation = list_view_base::horizontal;
    lv->ensure_polished();

    REQUIRE(lv->content_width == 400);
    REQUIRE(lv->content_height == 0);
    REQUIRE(visible_coords(*lv, false) == std::vector<unit>{0, 40, 80});

    // The view no longer drives y, so the rebuilt cells must not keep the
    // positions they had while the list was vertical.
    for (const auto& c : lv->children())
    {
        REQUIRE(c->y == 0);
    }
}

TEST_CASE("shrinking the model clamps the scroll position")
{
    trackable<vector_model<int>> model;
    for (int i = 0; i < 10; ++i)
    {
        model->append(i);
    }

    auto lv = make_view(model, 200, 100, 40);

    lv->content_y = 300; // maximum for 10 cells: 400 - 100
    lv->ensure_polished();
    REQUIRE(lv->content_y == 300);

    model->remove(0, 5);
    lv->ensure_polished();

    REQUIRE(lv->count == 5);
    REQUIRE(lv->content_height == 200);
    REQUIRE(lv->content_y == 100); // clamped to 200 - 100
}

TEST_CASE("resetting the model scrolls back to the beginning like Qt Quick")
{
    trackable<vector_model<int>> model{std::vector<int>(50, 0)};
    auto lv = make_view(model, 200, 100, 40);
    lv->content_y = 600;
    lv->ensure_polished();
    REQUIRE(lv->content_y == 600);

    model->reset(std::vector<int>(50, 1));
    REQUIRE(lv->current_index == 0);
    REQUIRE(lv->content_y == 0);

    // The current row is brought back into view after the reset.
    lv->current_index = 20;
    lv->content_y = 0;
    model->reset(std::vector<int>(50, 2));
    REQUIRE(lv->current_index == 20);
    REQUIRE(lv->content_y == 20 * 40 + 40 - 100);

    // Assigning another model starts from the beginning too.
    trackable<vector_model<int>> other{std::vector<int>(50, 3)};
    lv->current_index = 0;
    lv->content_y = 600;
    lv->set_model(other);
    REQUIRE(lv->content_y == 0);
}

TEST_CASE("ListView tracks the current row across model changes")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{10, 11, 12, 13}};
    auto view = make_ptr<list_view<int>>();
    view->width = 100;
    view->height = 80;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    REQUIRE(*view->current_index == -1);
    view->set_model(model);
    REQUIRE(*view->current_index == 0);
    REQUIRE(view->current_item->get());

    view->current_index = 2;
    model->insert(0, 9);
    REQUIRE(*view->current_index == 3);
    model->remove(0, 2);
    REQUIRE(*view->current_index == 1);
    model->remove(1);
    REQUIRE(*view->current_index == 1);
    REQUIRE(view->index_at(5, 25) == 1);
    REQUIRE(view->index_at(5, 70) == -1);
    model->remove(0, 2);
    REQUIRE(*view->current_index == -1);
    REQUIRE_FALSE(*view->current_item);
}

TEST_CASE("ListView positions the current row before the viewport has a size")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{0, 1, 2, 3, 4, 5}};
    auto view = make_ptr<list_view<int>>();
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    property<unit>* viewport = &view->height;
    const property<unit>* scroll = &view->content_y;
    SECTION("vertical")
    {
        view->width = 100;
    }
    SECTION("horizontal")
    {
        view->orientation = list_view_base::horizontal;
        view->height = 100;
        viewport = &view->width;
        scroll = &view->content_x;
    }

    view->set_model(model);
    REQUIRE(view->current_index == 0);
    REQUIRE(**scroll == 0);
    view->current_index = 3;
    REQUIRE(**scroll == 60);
    *viewport = 60;
    REQUIRE(**scroll == 60);
    REQUIRE(*view->current_item);
}

TEST_CASE("ListView keyboard navigation scrolls the current row into view")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};
    auto view = make_ptr<list_view<int>>();
    view->width = 100;
    view->height = 60;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    auto highlight = view->set_highlight<item>();
    REQUIRE(view->highlight_item->get() == highlight.get());
    REQUIRE(view->children().front() == highlight.get());

    const auto press = [&](key_code key) {
        key_event ev{key};
        view->key_pressed(ev);
        return ev.accepted;
    };
    REQUIRE(press(key_code::down));
    REQUIRE(press(key_code::down));
    REQUIRE(press(key_code::down));
    REQUIRE(*view->current_index == 3);
    REQUIRE(*view->content_y == 20);
    REQUIRE(*highlight->y == 60);
    REQUIRE(*highlight->width == 100);
    REQUIRE(view->current_item->get());
    REQUIRE(*view->current_item->get()->y == 60);

    view->current_index = 0;
    REQUIRE_FALSE(press(key_code::up));
    view->key_navigation_wraps = true;
    REQUIRE(press(key_code::up));
    REQUIRE(*view->current_index == 9);
    REQUIRE(*view->content_y == 140);
    REQUIRE_FALSE(press(key_code::left));

    view->position_view_at_index(5, list_view_base::center);
    REQUIRE(*view->content_y == 80);
    view->position_view_at_beginning();
    REQUIRE(*view->content_y == 0);
    view->position_view_at_end();
    REQUIRE(*view->content_y == 140);

    view->clear_highlight();
    REQUIRE_FALSE(highlight);
}

TEST_CASE(
    "ListView key navigation follows interactive until explicitly assigned")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{0, 1, 2, 3}};
    auto view = make_ptr<list_view<int>>();
    view->width = 100;
    view->height = 60;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    const auto down = [&] {
        key_event event{key_code::down};
        view->key_pressed(event);
        return event.accepted;
    };

    view->interactive = false;
    REQUIRE_FALSE(view->key_navigation_enabled);
    REQUIRE_FALSE(down());
    REQUIRE(view->current_index == 0);

    view->interactive = true;
    REQUIRE(view->key_navigation_enabled);
    REQUIRE(down());
    REQUIRE(view->current_index == 1);

    view->key_navigation_enabled = true;
    view->interactive = false;
    REQUIRE(view->key_navigation_enabled);
    REQUIRE(down());
    REQUIRE(view->current_index == 2);

    view->key_navigation_enabled = false;
    view->interactive = true;
    REQUIRE_FALSE(down());
    REQUIRE(view->current_index == 2);
}

TEST_CASE("ListView Contain aligns oversized cells to their beginning")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{0, 1, 2, 3, 4, 5}};
    auto view = make_ptr<list_view<int>>();
    view->width = 330;
    view->height = 330;
    view->cell_size = 420;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    const property<unit>* offset = &view->content_y;
    SECTION("Vertical")
    {
        view->orientation = list_view_base::vertical;
    }
    SECTION("Horizontal")
    {
        view->orientation = list_view_base::horizontal;
        offset = &view->content_x;
    }
    view->set_model(model);
    view->position_view_at_index(2, list_view_base::contain);
    REQUIRE(**offset == 840);
    view->position_view_at_index(2, list_view_base::contain);
    REQUIRE(**offset == 840);
    view->position_view_at_end();
    view->position_view_at_index(2, list_view_base::contain);
    REQUIRE(**offset == 840);

    view->position_view_at_beginning();
    view->position_view_at_index(2, list_view_base::ensure_visible);
    REQUIRE(**offset == 930);
    view->position_view_at_index(2, list_view_base::ensure_visible);
    REQUIRE(**offset == 930);
}

TEST_CASE("list_view visibility can be assigned and bound like any item")
{
    runtime host_runtime;
    auto view = make_ptr<list_view<int>>();
    property<bool> shown{true};
    view->visible = BIND_EQ(shown);
    shown = false;
    REQUIRE_FALSE(*view->visible);
    view->position_view_at_index(0, list_view_base::ensure_visible);
}

TEST_CASE("vector_model of bool returns stable references")
{
    vector_model<bool> flags({true, false, true});
    flags.append(false);
    const bool& first = flags.at(0);
    flags.set(1, true);
    REQUIRE(first);
    REQUIRE(flags.at(1));
    REQUIRE(&flags.at(2) == &flags.at(2));
    flags.update(3, [](bool& row) { row = true; });
    REQUIRE(flags.at(3));
}

TEST_CASE("list_view delegates are set up with their row data like QML")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{10, 11, 12}};
    auto view = make_ptr<list_view<int>>();
    view->width = view->height = 200;
    view->cell_size = 20;
    std::vector<std::pair<int, int>> seen;
    view->set_delegate<item>(
        [&](item&, property<int>& index, property<int>& data) {
            seen.emplace_back(*index, *data);
        });
    view->set_model(model);
    REQUIRE(seen ==
            std::vector<std::pair<int, int>>{{0, 10}, {1, 11}, {2, 12}});
}

TEST_CASE("list_view keeps a delegate alive while its handler resets the model")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{{10, 11, 12}};
    auto view = make_ptr<list_view<int>>();
    view->width = view->height = 200;
    view->cell_size = 20;
    std::function<void()> pressed_second_row;
    tracking_ptr<item> second_row;
    view->set_delegate<item>(
        [&](item& delegate, property<int>& index, property<int>& data) {
            if (*index != 1 || second_row)
            {
                return;
            }
            second_row = item::tracking_from(&delegate);
            pressed_second_row = [&model, &index, &data] {
                model->reset({20, 21});
                REQUIRE(*index == -1);
                REQUIRE(*data == 11);
            };
        });
    view->set_model(model);
    REQUIRE(second_row);
    auto handler = pressed_second_row;
    handler();
    REQUIRE(second_row);
    REQUIRE_FALSE(*second_row->visible);
    view->polish_tree();
    REQUIRE_FALSE(second_row);
    REQUIRE(*view->count == 2);
}

TEST_CASE("ListView keeps position and current index bindings when it moves "
          "itself")
{
    runtime host_runtime;
    trackable<vector_model<int>> model{std::vector<int>(20, 0)};
    property<unit> source_y{0};
    property<int> source_index{0};
    auto view = make_ptr<list_view<int>>();
    view->width = 100;
    view->height = 100;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    view->content_y = BIND_EQ(source_y);
    view->current_index = BIND_EQ(source_index);
    const auto follows = [&](unit y, int index) {
        source_index = index;
        source_y = y;
        return *view->content_y == y && *view->current_index == index;
    };

    view->position_view_at_index(15, list_view_base::beginning);
    REQUIRE(*view->content_y == 300);
    REQUIRE(follows(50, 4));

    source_y = 150;
    model->reset(std::vector<int>(30, 1));
    REQUIRE(*view->content_y == 0);
    REQUIRE(follows(70, 6));

    key_event down{key_code::down};
    view->key_pressed(down);
    REQUIRE(*view->current_index == 7);
    REQUIRE(follows(30, 3));

    model->insert(0, 7);
    REQUIRE(*view->current_index == 4);
    REQUIRE(follows(10, 1));
}

TEST_CASE(
    "ListView detaches from a local model and retires delegates at polish",
    "[model-lifetime]")
{
    runtime host;
    auto view = make_ptr<list_view<int>>();
    view->height = 40;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    item_ptr delegate;
    {
        trackable<vector_model<int>> rows{{1, 2, 3, 4, 5}};
        view->set_model(rows);
        view->current_index = 4;
        delegate = *view->current_item;
        REQUIRE(delegate);
        REQUIRE(*view->content_y > 0);
    }
    REQUIRE(*view->count == 0);
    REQUIRE(*view->current_index == -1);
    REQUIRE_FALSE(*view->current_item);
    REQUIRE(*view->content_y == 0);
    REQUIRE(delegate);
    CHECK_FALSE(*delegate->visible);
    view->content_y = 40;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {
        FAIL("Detached view created a delegate");
    });
    view->polish_tree();
    CHECK_FALSE(delegate);
    CHECK(view->children().empty());
}

TEST_CASE("ListView handles model destruction during delegate setup",
          "[model-lifetime]")
{
    auto view = make_ptr<list_view<int>>();
    auto rows = make_ptr<vector_model<int>>(std::vector<int>{1, 2});
    trackable<vector_model<int>> replacement{{3}};
    bool replace = false;
    SECTION("detach") {}
    SECTION("replace")
    {
        replace = true;
    }
    view->set_delegate<item>([&](item&, property<int>&, property<int>& data) {
        if (*data == 1)
        {
            rows.reset();
            if (replace)
            {
                view->set_model(replacement);
            }
        }
    });
    view->set_model(rows);
    view->polish_tree();
    CHECK(*view->count == (replace ? 1 : 0));
    CHECK(*view->current_index == (replace ? 0 : -1));
    CHECK(view->children().size() == (replace ? 1u : 0u));
    view->set_model(nullptr);
    replacement->append(4);
    CHECK(*view->count == 0);
}

TEST_CASE("ListView detaches during a delegate data notification",
          "[model-lifetime]")
{
    auto rows = make_ptr<vector_model<int>>(std::vector<int>{1, 2});
    auto view = make_ptr<list_view<int>>();
    view->height = 100;
    view->set_delegate<item>([&](item&, property<int>&, property<int>& data) {
        data.value_changed().connect([&](int value) {
            if (value == 3)
            {
                rows.reset();
            }
        });
    });
    view->set_model(rows);
    rows->set(0, 3);
    CHECK_FALSE(rows);
    CHECK(*view->count == 0);
    CHECK_FALSE(*view->current_item);
}

TEST_CASE("A model can expire while ListView retires delegates",
          "[model-lifetime]")
{
    auto rows = make_ptr<vector_model<int>>(std::vector<int>{1, 2});
    auto view = make_ptr<list_view<int>>();
    view->height = 100;
    view->set_delegate<item>([&](item&, property<int>& index, property<int>&) {
        index.value_changed().connect([&](int i) {
            if (i == -1)
            {
                rows.reset();
            }
        });
    });
    view->set_model(rows);
    view->orientation = list_view_base::horizontal;
    REQUIRE_FALSE(rows);
    CHECK(*view->count == 0);
    CHECK_FALSE(*view->current_item);
}

TEST_CASE(
    "ListView accepts a replacement after delegate setup detaches and throws",
    "[model-lifetime]")
{
    trackable<vector_model<int>> first{{1}}, replacement{{2, 3}};
    auto view = make_ptr<list_view<int>>();
    view->set_delegate<item>([&](item&, property<int>&, property<int>& data) {
        if (*data == 1)
        {
            view->set_model(nullptr);
            throw std::runtime_error{"setup failed"};
        }
    });
    REQUIRE_THROWS_AS(view->set_model(first), std::runtime_error);
    view->set_model(replacement);
    REQUIRE(*view->count == 2);
    REQUIRE(*view->current_item);
}

namespace {
struct index_fixture
{
    runtime host_runtime;
    trackable<vector_model<int>> model;
    ptr<list_view<int>> view = make_ptr<list_view<int>>();

    explicit index_fixture(int rows = 5) : model{std::vector<int>(rows, 0)}
    {
        view->width = view->height = 100;
        view->cell_size = 20;
        view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    }
    bool current(int index, bool has_item) const
    {
        INFO("index " << *view->current_index);
        CHECK(*view->current_index == index);
        CHECK(bool(*view->current_item) == has_item);
        return *view->current_index == index &&
               bool(*view->current_item) == has_item;
    }
};
} // namespace

// The expected indexes below were measured with Qt Quick 6.10.3.
TEST_CASE("ListView keeps an index cleared by the application")
{
    index_fixture f;
    f.view->set_model(f.model);
    auto highlight = f.view->set_highlight<item>();
    f.view->current_index = -1;
    REQUIRE(f.current(-1, false));
    REQUIRE_FALSE(highlight->visible);
    f.model->append(1);
    f.model->insert(0, 1);
    f.model->remove(0);
    REQUIRE(f.current(-1, false));
    f.model->reset(std::vector<int>(4, 0));
    REQUIRE(f.current(-1, false));
    f.model->remove(0, 4);
    f.model->append(1);
    REQUIRE(f.current(-1, false));

    f.view->decrement_current_index();
    REQUIRE(f.current(-1, false));
    f.view->increment_current_index();
    REQUIRE(f.current(0, true));
    REQUIRE(highlight->visible);

    f.view->current_index = -1;
    trackable<vector_model<int>> next{{1, 2}};
    f.view->set_model(next);
    REQUIRE(f.current(0, true));
    f.view->set_model(nullptr);
    REQUIRE(f.current(-1, false));
}

TEST_CASE("ListView selects the first row of a new model only")
{
    index_fixture f;
    SECTION("a new model starts over")
    {
        f.view->set_model(f.model);
        f.view->current_index = 3;
        trackable<vector_model<int>> next{{1, 2, 3, 4, 5}};
        f.view->set_model(next);
        REQUIRE(f.current(0, true));
    }
    SECTION("an index assigned before the first model is kept")
    {
        f.view->current_index = 2;
        REQUIRE(f.current(2, false));
        f.view->set_model(f.model);
        REQUIRE(f.current(2, true));
    }
    SECTION("a model reset keeps the index")
    {
        f.view->set_model(f.model);
        f.view->current_index = 3;
        f.model->reset(std::vector<int>(2, 0));
        REQUIRE(f.current(3, false));
        f.model->reset(std::vector<int>(5, 0));
        REQUIRE(f.current(3, true));
    }
    SECTION("the first rows of an empty model")
    {
        f.model->reset({});
        f.view->set_model(f.model);
        REQUIRE(f.current(-1, false));
        SECTION("select the first one") {}
        SECTION("again after the model has been emptied")
        {
            f.model->append(1);
            f.model->remove(0);
            REQUIRE(f.current(-1, false));
        }
        f.model->append(1);
        REQUIRE(f.current(0, true));
    }
}

TEST_CASE("ListView keeps an index without a row")
{
    index_fixture f{3};
    f.view->set_model(f.model);
    f.view->current_index = 7;
    REQUIRE(f.current(7, false));
    f.model->remove(0);
    REQUIRE(f.current(6, false));
    f.model->insert(0, 1);
    REQUIRE(f.current(7, false));
    f.view->increment_current_index();
    REQUIRE(f.current(7, false));
    f.view->decrement_current_index();
    REQUIRE(f.current(2, true));

    f.view->current_index = 1;
    f.model->remove(1);
    REQUIRE(f.current(1, true));
    f.model->remove(1);
    REQUIRE(f.current(0, true));
}
