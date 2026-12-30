#include <catch2/catch.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

using namespace circle;

TEST_CASE("Loader keeps a loaded editor's focus request within its scope")
{
    runtime host_runtime;
    scene view{480, 280};
    auto source = view.content_item()->add<item>();
    source->force_active_focus();
    auto proof = view.content_item()->add<loader>();
    proof->active = false;
    proof->asynchronous = true;
    proof->set_component<item>([](item& page) {
        auto notes = page.add<item>();
        notes->focus = true;
    });

    proof->active = true;
    REQUIRE(proof->status == loader::loading);
    view.content_item()->polish_tree();
    REQUIRE(proof->status == loader::ready);
    auto notes = (*proof->item)->children().front();
    REQUIRE(notes->focus);
    REQUIRE_FALSE(notes->active_focus);
    REQUIRE(source->active_focus);

    proof->force_active_focus();
    REQUIRE(notes->active_focus);
    REQUIRE(view.active_focus_item() == notes);
    proof->active = false;
    REQUIRE_FALSE(notes);
}

TEST_CASE("Loader owns replaces and releases its loaded component")
{
    trackable<loader> value;
    int loads = 0;
    value->loaded += [&] { ++loads; };
    value->set_component<rectangle>([](rectangle& child) {
        child.width = 80;
        child.height = 40;
    });
    REQUIRE(value->status == loader::ready);
    REQUIRE(*value->progress == 1);
    REQUIRE(*value->implicit_width == 80);
    auto first = *value->item;
    value->width = 120;
    REQUIRE(*first->width == 120);
    value->set_component<rectangle>();
    REQUIRE_FALSE(first);
    REQUIRE(loads == 2);
    value->active = false;
    REQUIRE_FALSE(*value->item);
    REQUIRE(value->status == loader::null);
    value->active = true;
    REQUIRE(value->status == loader::ready);
    REQUIRE(loads == 3);
}

TEST_CASE("Loader defers asynchronous creation and reports factory errors")
{
    trackable<loader> value;
    value->asynchronous = true;
    value->set_component<rectangle>();
    REQUIRE(value->status == loader::loading);
    REQUIRE_FALSE(*value->item);
    value->ensure_polished();
    REQUIRE(value->status == loader::ready);
    auto broken = make_ptr<component>(
        []() -> ptr<item> { throw std::runtime_error("factory"); });
    value->source_component = broken;
    value->ensure_polished();
    REQUIRE(value->status == loader::error);
}

TEST_CASE("Loader preserves mutable component setup state between loads",
          "[loader]")
{
    runtime host;
    scene view{100, 100};
    auto value = view.content_item()->add<loader>();
    value->set_component<item>([generation = 0](item& child) mutable {
        child.width = static_cast<unit>(++generation);
    });
    REQUIRE(value->status == loader::ready);
    REQUIRE(*value->item);
    REQUIRE((*value->item)->width == Approx(1));
    value->active = false;
    REQUIRE_FALSE(*value->item);
    REQUIRE(value->status == loader::null);
    value->active = true;
    REQUIRE(value->status == loader::ready);
    REQUIRE((*value->item)->width == Approx(2));
}

TEST_CASE(
    "Loader negotiates each size axis without replacing natural child bindings",
    "[loader][geometry]")
{
    for (int mode = 0; mode < 4; ++mode)
    {
        for (bool explicit_content : {false, true})
        {
            CAPTURE(mode, explicit_content);
            property<unit> natural_width{160}, natural_height{70};
            property<unit> content_width{190}, content_height{90};
            property<unit> forced_width{260}, forced_height{120};
            trackable<loader> value;
            if (mode & 1)
            {
                value->width = BIND_EQ(forced_width);
            }
            if (mode & 2)
            {
                value->height = BIND_EQ(forced_height);
            }
            value->set_component<rectangle>([&](rectangle& child) {
                child.implicit_width = BIND_EQ(natural_width);
                child.implicit_height = BIND_EQ(natural_height);
                if (explicit_content)
                {
                    child.width = BIND_EQ(content_width);
                    child.height = BIND_EQ(content_height);
                }
            });
            auto verify = [&] {
                value->ensure_polished();
                auto child = *value->item;
                REQUIRE(child);
                const auto natural_w =
                    explicit_content ? *content_width : *natural_width;
                const auto natural_h =
                    explicit_content ? *content_height : *natural_height;
                CHECK(value->width ==
                      Approx(mode & 1 ? *forced_width : natural_w));
                CHECK(value->height ==
                      Approx(mode & 2 ? *forced_height : natural_h));
                CHECK(value->implicit_width ==
                      Approx(mode & 1 ? *natural_width : natural_w));
                CHECK(value->implicit_height ==
                      Approx(mode & 2 ? *natural_height : natural_h));
                CHECK(child->width == Approx(*value->width));
                CHECK(child->height == Approx(*value->height));
                CHECK(child->implicit_width == Approx(*natural_width));
                CHECK(child->implicit_height == Approx(*natural_height));
            };
            verify();
            natural_width = 210;
            natural_height = 100;
            verify();
            content_width = 230;
            content_height = 110;
            verify();
            forced_width = 300;
            forced_height = 140;
            verify();
            value->active = false;
            value->active = true;
            verify();
        }
    }
}

TEST_CASE("Loader detects an explicit size equal to its current implicit size",
          "[loader][geometry]")
{
    property<unit> content_width{190}, content_height{90};
    trackable<loader> value;
    value->set_component<rectangle>([&](rectangle& child) {
        child.implicit_width = 160;
        child.implicit_height = 70;
        child.width = BIND_EQ(content_width);
        child.height = BIND_EQ(content_height);
    });
    CHECK(value->implicit_width == Approx(190));
    CHECK(value->implicit_height == Approx(90));
    value->width = 190;
    value->height = 90;
    value->ensure_polished();
    CHECK(value->implicit_width == Approx(160));
    CHECK(value->implicit_height == Approx(70));
    content_width = 230;
    content_height = 110;
    CHECK(value->width == Approx(190));
    CHECK(value->height == Approx(90));
    CHECK((*value->item)->width == Approx(230));
    CHECK((*value->item)->height == Approx(110));
    value->width = 200;
    CHECK((*value->item)->width == Approx(200));
    CHECK((*value->item)->height == Approx(90));
    content_width = 240;
    content_height = 120;
    CHECK((*value->item)->width == Approx(200));
    CHECK((*value->item)->height == Approx(90));
}

TEST_CASE("Loader accepts direct child resizing until its own geometry changes",
          "[loader][geometry]")
{
    trackable<loader> value;
    value->width = 260;
    value->height = 120;
    value->set_component<rectangle>([](rectangle& child) {
        child.implicit_width = 160;
        child.implicit_height = 70;
        child.width = 190;
        child.height = 90;
    });
    auto child = *value->item;
    child->width = 275;
    child->height = 135;
    CHECK(value->width == Approx(260));
    CHECK(value->height == Approx(120));
    CHECK(child->width == Approx(275));
    CHECK(child->height == Approx(135));
    CHECK(value->implicit_width == Approx(160));
    CHECK(value->implicit_height == Approx(70));
    value->width = 300;
    CHECK(child->width == Approx(300));
    CHECK(child->height == Approx(120));
}

TEST_CASE(
    "Loader progress tracks its prepared source independently of incubation",
    "[loader][progress]")
{
    trackable<loader> value;
    CHECK(*value->progress == 0);
    value->active = false;
    value->set_component<rectangle>();
    CHECK(value->status == loader::null);
    CHECK_FALSE(*value->item);
    CHECK(*value->progress == 1);
    value->asynchronous = true;
    value->active = true;
    CHECK(value->status == loader::loading);
    CHECK_FALSE(*value->item);
    CHECK(*value->progress == 1);
    value->ensure_polished();
    CHECK(value->status == loader::ready);
    CHECK(*value->item);
    CHECK(*value->progress == 1);
    value->active = false;
    CHECK(value->status == loader::null);
    CHECK_FALSE(*value->item);
    CHECK(*value->progress == 1);
    value->asynchronous = false;
    value->active = true;
    auto broken = make_ptr<component>(
        []() -> ptr<item> { throw std::runtime_error("factory"); });
    value->source_component = broken;
    CHECK(value->status == loader::error);
    CHECK_FALSE(*value->item);
    CHECK(*value->progress == 1);
    value->source_component = tracking_ptr<component>{};
    CHECK(value->status == loader::null);
    CHECK_FALSE(*value->item);
    CHECK(*value->progress == 0);
}
