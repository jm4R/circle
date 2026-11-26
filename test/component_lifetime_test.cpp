#include <catch2/catch.hpp>
#include <circle/component.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <memory>
#include <stdexcept>
using namespace circle;
namespace {
struct factory_lifetime
{
    int* destroyed;
    ~factory_lifetime() { ++*destroyed; }
};
} // namespace
TEST_CASE("A component keeps its factory captures alive when creation deletes "
          "the component",
          "[component][factory-lifetime]")
{
    int destroyed = 0, during = -1;
    ptr<component> source;
    auto lifetime = std::make_shared<factory_lifetime>();
    lifetime->destroyed = &destroyed;
    source = make_ptr<component>(
        [lifetime = std::move(lifetime), &source, &destroyed, &during] {
            auto* observed = &during;
            auto* count = &destroyed;
            source = nullptr;
            *observed = *count;
            return ptr<item>{make_ptr<rectangle>()};
        });
    auto result = source->create();
    CHECK_FALSE(source);
    CHECK(result);
    CHECK(during == 0);
    CHECK(destroyed == 1);
}
TEST_CASE("A component keeps its factory captures alive through deletion and "
          "an exception",
          "[component][factory-lifetime]")
{
    int destroyed = 0, during = -1;
    ptr<component> source;
    auto lifetime = std::make_shared<factory_lifetime>();
    lifetime->destroyed = &destroyed;
    source = make_ptr<component>([lifetime = std::move(lifetime), &source,
                                  &destroyed, &during]() -> ptr<item> {
        auto* observed = &during;
        auto* count = &destroyed;
        source = nullptr;
        *observed = *count;
        throw std::runtime_error("creation");
    });
    CHECK_THROWS_AS(source->create(), std::runtime_error);
    CHECK_FALSE(source);
    CHECK(during == 0);
    CHECK(destroyed == 1);
}
TEST_CASE("A component preserves its mutable factory during nested and "
          "repeated creation",
          "[component][factory-lifetime]")
{
    ptr<component> source;
    ptr<item> nested;
    source = make_ptr<component>([generation = 0, &source, &nested]() mutable {
        const auto current = ++generation;
        if (current == 1)
        {
            nested = source->create();
        }
        auto child = make_ptr<rectangle>();
        child->width = static_cast<unit>(current);
        return ptr<item>{std::move(child)};
    });
    auto first = source->create();
    REQUIRE(nested);
    CHECK(first->width == Approx(1));
    CHECK(nested->width == Approx(2));
    CHECK(source->create()->width == Approx(3));
}

namespace {
void mutate_loader_from_factory(bool replace, bool fail_after)
{
    auto outer = make_ptr<loader>();
    outer->width = 300;
    outer->height = 110;
    tracking_ptr<loader> inner;
    outer->set_component<loader>([&](loader& child) {
        inner = object::tracking_from(&child);
        child.active = false;
    });
    int destroyed = 0, during = -1;
    auto lifetime = std::make_shared<factory_lifetime>();
    lifetime->destroyed = &destroyed;
    inner->active = true;
    inner->set_component<rectangle>([lifetime = std::move(lifetime),
                                     owner = object::tracking_from(outer.get()),
                                     inner, &destroyed, &during, replace,
                                     fail_after](rectangle& child) mutable {
        auto host = owner;
        auto slot = inner;
        auto* observed = &during;
        auto* count = &destroyed;
        const bool fail = fail_after;
        child.width = 160;
        child.height = 70;
        if (replace)
        {
            slot->set_component<rectangle>([](rectangle& next) {
                next.implicit_width = 230;
                next.implicit_height = 70;
            });
        }
        else
        {
            host->active = false;
        }
        *observed = *count;
        if (fail)
        {
            throw std::runtime_error("obsolete factory");
        }
    });
    outer->ensure_polished();
    CHECK(during == 0);
    CHECK(destroyed == 1);
    if (replace)
    {
        REQUIRE(inner);
        REQUIRE(*inner->item);
        CHECK(inner->status == loader::ready);
        CHECK((*inner->item)->width == Approx(300));
        CHECK((*inner->item)->height == Approx(110));
    }
    else
    {
        CHECK_FALSE(inner);
        CHECK_FALSE(*outer->item);
        CHECK(outer->status == loader::null);
    }
}
} // namespace
TEST_CASE("A Loader factory retains captures while deleting its owner",
          "[component][factory-lifetime]")
{
    mutate_loader_from_factory(false, false);
}
TEST_CASE(
    "A Loader factory retains captures while deleting its owner then throwing",
    "[component][factory-lifetime]")
{
    mutate_loader_from_factory(false, true);
}
TEST_CASE("A Loader factory retains captures while replacing its source",
          "[component][factory-lifetime]")
{
    mutate_loader_from_factory(true, false);
}
TEST_CASE("A Loader factory retains captures while replacing its source then "
          "throwing",
          "[component][factory-lifetime]")
{
    mutate_loader_from_factory(true, true);
}
