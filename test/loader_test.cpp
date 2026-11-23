#include <catch2/catch.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

using namespace circle;

TEST_CASE("Loader owns replaces and releases its loaded component")
{
    loader value;
    int loads = 0;
    value.loaded += [&] { ++loads; };
    value.set_component<rectangle>([](rectangle& child) {
        child.width = 80;
        child.height = 40;
    });
    REQUIRE(value.status == loader::ready);
    REQUIRE(*value.progress == 1);
    REQUIRE(*value.implicit_width == 80);
    auto first = *value.item;
    value.width = 120;
    REQUIRE(*first->width == 120);
    value.set_component<rectangle>();
    REQUIRE_FALSE(first);
    REQUIRE(loads == 2);
    value.active = false;
    REQUIRE_FALSE(*value.item);
    REQUIRE(value.status == loader::null);
    value.active = true;
    REQUIRE(value.status == loader::ready);
    REQUIRE(loads == 3);
}

TEST_CASE("Loader defers asynchronous creation and reports factory errors")
{
    loader value;
    value.asynchronous = true;
    value.set_component<rectangle>();
    REQUIRE(value.status == loader::loading);
    REQUIRE_FALSE(*value.item);
    value.ensure_polished();
    REQUIRE(value.status == loader::ready);
    auto broken = make_ptr<component>(
        []() -> ptr<item> { throw std::runtime_error("factory"); });
    value.source_component = broken;
    value.ensure_polished();
    REQUIRE(value.status == loader::error);
}

TEST_CASE("Loader preserves mutable component setup state between loads",
          "[loader]")
{
    runtime host;
    scene view{100, 100};
    auto value = view.content_item->add<loader>();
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
