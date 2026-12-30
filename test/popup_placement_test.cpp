#include <array>
#include <catch2/catch.hpp>
#include <circle/all.hpp>
#include <circle/controls/popup.hpp>
#include <circle/shortcut.hpp>
using namespace circle;
namespace {
struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 300, 200};
    tracking_ptr<item> host = view.content_item()->add<item>();
    fixture()
    {
        host->x = 40;
        host->y = 30;
        host->width = 60;
        host->height = 20;
    }
    template <typename P = popup>
    tracking_ptr<P> make(unit w, unit h)
    {
        auto p = host->template add<P>();
        auto c = p->template add<item>();
        c->implicit_width = w;
        c->implicit_height = h;
        return p;
    }
};
void check(popup& p, float wx, float wy, float w, float h, float x, float y)
{
    const auto o = p.map_to_scene(0, 0);
    INFO("win=(" << o.first << "," << o.second << ") size=" << *p.width << "x"
                 << *p.height << " x=" << *p.x << " y=" << *p.y);
    CHECK(o.first == Approx(wx).margin(.51));
    CHECK(o.second == Approx(wy).margin(.51));
    CHECK(*p.width == Approx(w));
    CHECK(*p.height == Approx(h));
    CHECK(*p.x == Approx(x).margin(.51));
    CHECK(*p.y == Approx(y).margin(.51));
}
} // namespace
// Every expected number below was printed by Qt 6.10.3, Basic style.
TEST_CASE_METHOD(fixture, "Popup geometry matches Qt")
{
    struct row
    {
        const char* n;
        float x, y, m;
        bool big, expl;
        float r[6];
    };
    const row rows[] = {
        {"-1 overflow",
         230,
         150,
         -1,
         false,
         false,
         {270, 180, 124, 104, 230, 150}},
        {"-1 negative",
         -90,
         -70,
         -1,
         false,
         false,
         {-50, -40, 124, 104, -90, -70}},
        {"-1 big", 0, 0, -1, true, false, {40, 30, 524, 424, 0, 0}},
        {"-1 explicit", 0, 0, -1, false, true, {40, 30, 500, 400, 0, 0}},
        {"0 overflow", 230, 150, 0, false, false, {176, 96, 124, 104, 136, 66}},
        {"0 negative", -90, -70, 0, false, false, {0, 0, 124, 104, -40, -30}},
        {"0 big", 0, 0, 0, true, false, {0, 0, 300, 200, -40, -30}},
        {"0 explicit", 0, 0, 0, false, true, {0, 0, 500, 400, -40, -30}},
        {"10 overflow",
         230,
         150,
         10,
         false,
         false,
         {166, 86, 124, 104, 126, 56}},
        {"10 negative",
         -90,
         -70,
         10,
         false,
         false,
         {10, 10, 124, 104, -30, -20}},
        {"10 big", 0, 0, 10, true, false, {10, 10, 280, 180, -30, -20}},
        {"10 explicit", 0, 0, 10, false, true, {10, 10, 500, 400, -30, -20}}};
    for (const auto& r : rows)
    {
        INFO(r.n);
        auto p = make(r.big ? 500 : 100, r.big ? 400 : 80);
        p->margins = r.m;
        p->x = r.x;
        p->y = r.y;
        if (r.expl)
        {
            p->width = 500;
            p->height = 400;
        }
        p->open();
        check(*p, r.r[0], r.r[1], r.r[2], r.r[3], r.r[4], r.r[5]);
        p->close();
    }
}
TEST_CASE_METHOD(fixture, "Popup centering and single margins match Qt")
{
    auto big = make(500, 400);
    big->anchors.center_in(view.overlay());
    big->open();
    {
        const auto o = big->map_to_scene(0, 0);
        CHECK(o.first == 0);
        CHECK(o.second == 0);
        CHECK(*big->width == 300);
        CHECK(*big->height == 200);
    }
    big->margins = 10;
    CHECK(*big->width == 280);
    CHECK(*big->height == 180);
    big->close();
    auto a = make(100, 80);
    a->anchors.center_in(host);
    a->open();
    check(*a, 8, -12, 124, 104, -32, -42);
    a->margins = 0;
    check(*a, 8, 0, 124, 104, -32, -30);
    a->close();
    auto c = make(100, 80);
    c->left_margin = 10;
    c->x = -90;
    c->y = -70;
    c->open();
    check(*c, 10, -40, 124, 104, -30, -70);
    c->close();
    auto d = make(100, 80);
    d->bottom_margin = 10;
    d->x = 230;
    d->y = 150;
    d->open();
    check(*d, 270, 86, 124, 104, 230, 56);
    d->close();
    auto e = make(500, 400);
    e->top_margin = 10;
    e->bottom_margin = 10;
    e->open();
    check(*e, 40, 10, 524, 180, 0, -20);
}
TEST_CASE_METHOD(fixture, "Popup follows parent, window and content")
{
    auto p = make(100, 80);
    p->x = 50;
    p->y = 50;
    p->open();
    check(*p, 90, 80, 124, 104, 50, 50);
    host->x = 60;
    check(*p, 110, 80, 124, 104, 50, 50);
    host->x = 40;
    p->close();
    auto q = make(100, 300);
    q->margins = 0;
    q->open();
    view.height = 120;
    check(*q, 40, 0, 124, 120, 0, -30);
    view.height = 260;
    check(*q, 40, 0, 124, 260, 0, -30);
    view.height = 700;
    check(*q, 40, 30, 124, 324, 0, 0); // back at the requested place
}
TEST_CASE_METHOD(fixture, "Popup dialog fits like Qt")
{
    auto d = make<dialog>(100, 400);
    d->title = "Title";
    d->standard_buttons = dialog::ok | dialog::cancel;
    d->anchors.center_in(view.overlay());
    d->open();
    CHECK(*d->height == 200);
    const auto f = (*d->footer)->map_to_scene(0, 0);
    CHECK(f.second + *(*d->footer)->height <= 200);
    CHECK(f.second > 0);
    view.height = 900;
    CHECK(*d->height == *d->implicit_height);
}
TEST_CASE_METHOD(fixture, "Popup keeps bindings through placement")
{
    property<unit> source{230};
    auto p = make(100, 80);
    p->margins = 0;
    p->x = BIND_EQ(source);
    p->open();
    CHECK(*p->x == Approx(136));
    CHECK(p->x.has_provider());
    source = 20;
    CHECK(*p->x == Approx(20));
    view.width = 100;
    view.width = 900;
    CHECK(p->x.has_provider());
    CHECK(p->width.has_provider());
    source = 230;
    CHECK(*p->x == Approx(230));
}
TEST_CASE_METHOD(fixture, "Popup lifetime")
{
    auto page = make_ptr<item>();
    view.content_item()->add(page);
    auto p = page->add<popup>();
    p->add<item>();
    p->open();
    item_ptr panel = p->child_host().parent();
    CHECK(p->parent() == page);
    CHECK(page->children().empty());
    SECTION("page destroyed")
    {
        page.reset();
        CHECK_FALSE(p);
        CHECK_FALSE(panel);
        view.overlay()->polish_tree();
        view.snapshot();
    }
    SECTION("page hidden")
    {
        page->visible = false;
        CHECK(*p->visible);
    }
    SECTION("page destroyed during the exit animation")
    {
        auto t = make_ptr<transition>();
        t->animate(&item::opacity, {}, 0, 100);
        p->exit = t;
        p->close();
        CHECK(*p->visible);
        host_runtime.advance(std::chrono::milliseconds{50});
        page.reset();
        CHECK_FALSE(p);
        host_runtime.advance(std::chrono::milliseconds{100});
    }
    SECTION("page destroyed from a handler")
    {
        p->about_to_hide.connect([&] { page.reset(); });
        p->close();
        CHECK_FALSE(p);
    }
    SECTION("page destroyed from closed")
    {
        p->closed.connect([&] { page.reset(); });
        p->close();
        CHECK_FALSE(p);
    }
}
TEST_CASE_METHOD(fixture, "Popup animations")
{
    auto t = make_ptr<transition>();
    auto p = make(16, 6);
    SECTION("opacity")
    {
        t->animate(&item::opacity, 0, 1, 100);
        p->opacity = .8f;
        p->enter = t;
        p->open();
        CHECK_FALSE(*p->opened);
        host_runtime.advance(std::chrono::milliseconds{50});
        CHECK(*p->opacity == Approx(.5).margin(.05));
        host_runtime.advance(std::chrono::milliseconds{60});
        CHECK(*p->opened);
        CHECK(*p->opacity == Approx(.8));
    }
    SECTION("position is relative to the parent")
    {
        t->animate(&item::x, 100, 0, 100);
        p->enter = t;
        p->open();
        host_runtime.advance(std::chrono::milliseconds{50});
        CHECK(p->map_to_scene(0, 0).first == Approx(90).margin(3));
        host->x = 45;
        host_runtime.advance(std::chrono::milliseconds{100});
        CHECK(p->map_to_scene(0, 0).first == Approx(45));
    }
}
TEST_CASE_METHOD(fixture, "Popup focus, keys and stacking")
{
    auto field = view.content_item()->add<text_field>();
    field->width = 80;
    field->height = 30;
    field->force_active_focus();
    auto press = [&](key_code k) {
        key_event e;
        e.key = k;
        view.send_key_event(e);
    };
    auto plain = make(10, 10);
    plain->open();
    CHECK(*field->active_focus);
    press(key_code::escape);
    CHECK(*plain->visible);
    plain->close();
    auto d = make<dialog>(50, 20);
    d->standard_buttons = dialog::ok | dialog::cancel;
    d->modal = true;
    d->open();
    CHECK(*d->active_focus);
    CHECK_FALSE(*field->active_focus);
    CHECK(view.move_focus());
    CHECK(*d->active_focus);
    auto second = make<dialog>(50, 20);
    second->open();
    CHECK(*second->active_focus);
    press(key_code::escape);
    CHECK_FALSE(*second->visible);
    CHECK(*d->active_focus);
    press(key_code::escape);
    CHECK_FALSE(*d->visible);
    CHECK(*field->active_focus);
    auto a = make(50, 50), b = make(50, 50);
    a->open();
    b->open();
    CHECK(view.overlay()->find_mouse_target(60, 50) != nullptr);
    auto top = [&](popup& p) {
        return detail::popup_of(view.overlay()->find_mouse_target(60, 50)) ==
               &p;
    };
    CHECK(top(*b));
    a->close();
    a->open();
    CHECK(top(*a));
}
TEST_CASE_METHOD(fixture, "Popup scrolled and scaled parents")
{
    auto f = view.content_item()->add<flickable>();
    f->width = 300;
    f->height = 100;
    f->content_height = 500;
    auto inner = f->add<item>();
    inner->y = 50;
    auto p = inner->add<popup>();
    p->padding = 0;
    p->y = 20;
    p->width = 40;
    p->height = 30;
    p->open();
    CHECK(p->map_to_scene(0, 0).second == Approx(70));
    f->content_y = 30;
    CHECK(p->map_to_scene(0, 0).second == Approx(40));
    auto outer = view.content_item()->add<item>();
    outer->x = outer->y = 10;
    outer->width = outer->height = 100;
    outer->transform_origin = item::top_left;
    outer->scale = 2;
    auto h = outer->add<item>();
    h->x = h->y = 10;
    h->width = 50;
    h->height = 20;
    auto s = h->add<popup>();
    s->padding = 0;
    s->x = s->y = 5;
    s->width = 40;
    s->height = 30;
    s->open();
    const auto o = s->map_to_scene(0, 0), e = s->map_to_scene(40, 30);
    CHECK(o.first == Approx(40));
    CHECK(o.second == Approx(40));
    CHECK(e.first == Approx(80));
    CHECK(e.second == Approx(70));
    CHECK(*s->x == Approx(5));
}
TEST_CASE_METHOD(fixture, "Popup draws over content and blocks input")
{
    auto back = view.content_item()->add<button>();
    back->width = 300;
    back->height = 200;
    int clicks = 0;
    back->clicked += [&] { ++clicks; };
    auto p = make(100, 80);
    p->modal = true;
    p->close_policy = popup::no_auto_close;
    auto r = p->add<rectangle>();
    r->color = color{0xff0000};
    r->width = r->height = 30;
    p->open();
    auto click = [&](float x, float y) {
        pointer_event e;
        e.type = pointer_event_type::press;
        e.button = mouse_button::left;
        e.position = {x, y};
        view.send_pointer_event(e);
        e.type = pointer_event_type::release;
        e.accepted = false;
        view.send_pointer_event(e);
    };
    click(10, 10);
    click(80, 60);
    CHECK(clicks == 0);
    p->close();
    click(10, 10);
    CHECK(clicks == 1);
    p->open();
    view.snapshot();
}
COMPONENT(popup, options_popup)
{
    BODY(options_popup)
    {
        obj.margins = 4;
        CHILD(column_layout, column)
        {
            anchors.fill(parent);
            CHILD(circle::label, caption)
            {
                obj.text = "Options";
            }
            CHILD(check_box, box)
            {
                obj.text = "Enabled";
            }
        }
    }
};
COMPONENT(item, options_page)
{
    DECLARE(options_popup, options);
    DECLARE(button, trigger);
    BODY(options_page)
    {
        CHILD(button, trigger)
        {
            obj.text = "Open";
            obj.clicked += SLOT
            {
                root->options->open();
            };
        }
        CHILD(options_popup, options)
        {
            obj.y = BIND_EQ(root->trigger->height);
            obj.modal = true;
        }
        CHILD(popup, inline_popup)
        {
            obj.padding = 3;
            anchors.center_in(root);
            CHILD(circle::label, text)
            {
                obj.text = "hi";
            }
        }
    }
};
TEST_CASE_METHOD(fixture, "Popup works in the declarative DSL")
{
    auto page = view.content_item()->add<options_page>();
    page->width = 200;
    page->height = 100;
    CHECK(page->children().size() == 1);
    CHECK(page->options->parent() == page);
    page->options->open();
    view.overlay()->polish_tree();
    CHECK(*page->options->opened);
    CHECK(*page->options->implicit_width > 24);
    const auto column = page->options->content_item->get()->children()[0];
    CHECK(column->parent() == *page->options->content_item);
    CHECK(*column->width == Approx(*page->options->width - 24));
    view.height = 600;
    page->trigger->height = 50;
    CHECK(*page->options->y == Approx(50));
    CHECK(page->options->y.has_provider());
}

TEST_CASE_METHOD(fixture, "Popup paints its panel, content and shade")
{
    auto page = view.content_item()->add<rectangle>();
    page->width = 300;
    page->height = 200;
    page->color = color{0x00ff00};
    auto p = make(100, 80);
    p->modal = true;
    auto r = p->content_item->get()->children()[0]->add<rectangle>();
    r->color = color{0xff0000};
    r->width = r->height = 30;
    p->open();
    runtime_activation active{host_runtime};
    raster_target target{300, 200};
    view.render(target);
    const auto at = [&](int x, int y) {
        const auto* px =
            reinterpret_cast<const unsigned char*>(target.pixels()) +
            y * target.row_bytes() + x * 4;
        return std::array<int, 3>{px[0], px[1], px[2]};
    };
    const auto inside = at(60, 50), padding = at(46, 60), outside = at(5, 5);
    INFO(inside[0] << "," << inside[1] << "," << inside[2] << " | "
                   << padding[0] << "," << padding[1] << "," << padding[2]
                   << " | " << outside[0] << "," << outside[1] << ","
                   << outside[2]);
    CHECK((inside[1] == 0));
    CHECK((padding[0] == 255 && padding[1] == 255 && padding[2] == 255));
    CHECK((outside[1] < 255 && outside[1] > 100));
}
TEST_CASE_METHOD(fixture, "Popup content growing while open stays fitted")
{
    auto p = make(100, 80);
    p->margins = 0;
    p->x = 190;
    p->y = 90;
    p->open();
    check(*p, 176, 96, 124, 104, 136, 66);
    p->content_item->get()->children()[0]->implicit_width = 200;
    check(*p, 76, 96, 224, 104, 36, 66);
}
TEST_CASE_METHOD(fixture, "Popup is shown while its page is in a scene")
{
    auto page = make_ptr<item>();
    auto p = page->add<popup>();
    p->add<item>();
    p->open();
    CHECK(detail::popup_of(view.overlay()->find_mouse_target(5, 5)) == nullptr);
    view.content_item()->add(page);
    CHECK(detail::popup_of(view.overlay()->find_mouse_target(5, 5)) == p.get());
    auto away = make_ptr<item>();
    away->add(page);
    CHECK(detail::popup_of(view.overlay()->find_mouse_target(5, 5)) == nullptr);
}

// Sizes measured with Qt 6.10.3, Basic style, in the same 300 x 200 window.
TEST_CASE_METHOD(fixture, "A menu taller than the window scrolls")
{
    auto value = view.content_item()->add<menu>();
    for (int i = 0; i < 20; ++i)
    {
        value->add_item("Item");
    }
    value->open_at(50, 40);
    view.overlay()->polish_tree();
    CHECK(*value->height == 200);
    CHECK(value->map_to_scene(0, 0).second == 0);
    auto last = value->item_at(19);
    CHECK(last->map_to_scene(0, 0).second >= 200);
    value->current_index = 19;
    view.overlay()->polish_tree();
    CHECK(last->map_to_scene(0, *last->height).second == Approx(200));
    CHECK(*last->active_focus);
    value->current_index = 0;
    CHECK(value->item_at(0)->map_to_scene(0, 0).second == Approx(0));
    wheel_event wheel{};
    wheel.position = {60, 100};
    wheel.angle_delta = {0, -1};
    view.send_wheel_event(wheel);
    CHECK(value->item_at(0)->map_to_scene(0, 0).second < 0);
    view.height = 2000;
    CHECK(*value->height == *value->implicit_height);
}
TEST_CASE_METHOD(fixture, "A combo box list fits the window and opens above")
{
    auto combo = view.content_item()->add<combo_box>();
    combo->model = std::vector<std::string>(30, "x");
    combo->x = 20;
    combo->y = 150;
    combo->width = 140;
    combo->popup_open = true;
    view.overlay()->polish_tree();
    auto* list = detail::popup_of(view.overlay()->find_mouse_target(30, 100));
    REQUIRE(list);
    CHECK(*list->height == 188);
    CHECK(list->map_to_scene(0, 0).second == 6);
    CHECK(list->map_to_scene(0, 0).first == 20);
    combo->popup_open = false;
    view.height = 400;
    combo->model = std::vector<std::string>(5, "x");
    combo->y = 350;
    combo->popup_open = true;
    CHECK(list->map_to_scene(0, *list->height).second <= 350);
    CHECK(*list->height == *list->implicit_height);
    combo->y = 10;
    view.overlay()->polish_tree();
    view.snapshot();
    CHECK(list->map_to_scene(0, 0).second > 10);
}
TEST_CASE_METHOD(fixture, "A combo box list shows and selects a scrolled row")
{
    auto combo = view.content_item()->add<combo_box>();
    std::vector<std::string> model;
    for (int i = 0; i < 30; ++i)
    {
        model.push_back(std::to_string(i));
    }
    combo->model = model;
    combo->width = 140;
    combo->current_index = 29;
    combo->popup_open = true;
    view.overlay()->polish_tree();
    int activated = -1;
    combo->activated += [&](int index) { activated = index; };
    auto* list = detail::popup_of(view.overlay()->find_mouse_target(30, 100));
    REQUIRE(list);
    const auto bottom = list->map_to_scene(0, *list->height).second;
    pointer_event e;
    e.type = pointer_event_type::press;
    e.button = mouse_button::left;
    e.buttons = mouse_buttons::left;
    e.position = {30, bottom - 5};
    view.send_pointer_event(e);
    e.type = pointer_event_type::release;
    e.buttons = mouse_buttons::none;
    e.accepted = false;
    view.send_pointer_event(e);
    CHECK(activated == 29);
    CHECK_FALSE(*combo->popup_open);
}
TEST_CASE_METHOD(fixture, "A long tool tip wraps inside the window margins")
{
    auto tip = host->add<tool_tip>();
    tip->text = "a long tool tip text that is much wider than the window it is "
                "shown in, really much wider than that";
    const unit one_line = light_theme().small_control_height + 4;
    tip->open();
    view.overlay()->polish_tree();
    CHECK(*tip->width == 288);
    CHECK(tip->map_to_scene(0, 0).first == 6);
    CHECK(*tip->height > one_line);
    CHECK(*tip->height < 100);
}
