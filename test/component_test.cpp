#include <circle/component.hpp>
#include <circle/rectangle.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("empty runtime component creates no item")
{
    component value;

    REQUIRE_FALSE(value);
    REQUIRE_FALSE(value.create());
}

TEST_CASE("runtime component creates a fresh item on every request")
{
    int calls = 0;
    component value{component::factory_t{[&] {
        ++calls;
        return make_ptr<rectangle>();
    }}};

    auto first = value.create();
    auto second = value.create();

    REQUIRE(value);
    REQUIRE(calls == 2);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(first.get() != second.get());
    REQUIRE(dynamic_cast<rectangle*>(first.get()) != nullptr);
    REQUIRE(dynamic_cast<rectangle*>(second.get()) != nullptr);
}

TEST_CASE("runtime component copies retain factory identity")
{
    auto value = make_component<rectangle>();
    auto copy = value;

    REQUIRE(copy == value);
    REQUIRE(copy.create());
}
