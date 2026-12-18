#include <catch2/catch.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <stdexcept>
using namespace circle;
namespace {
class live_role_tile : public item
{
public:
    property<int> index{-1}, value{0}, doubled{0};
    live_role_tile()
    {
        width = 70;
        height = 52;
        doubled = BIND((value, v), v * 2);
    }
};
void read_during_setup(int mode)
{
    trackable<vector_model<int>> model, detached;
    auto target = make_ptr<row>();
    target->spacing = 8;
    auto head = target->add<rectangle>();
    head->width = 64;
    head->height = 52;
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    auto tail = target->add<rectangle>();
    tail->width = 64;
    tail->height = 52;
    int created = 0, observed_value = -1, observed_index = -1,
        observed_binding = -1, observed_count = -1, observed_created = -1;
    bool armed = false, fired = false;
    rep->set_delegate<live_role_tile>([&](live_role_tile& chip,
                                          property<int>& index,
                                          property<int>& data) {
        chip.index = BIND_EQ(index);
        chip.value = BIND_EQ(data);
        ++created;
        const int trigger = mode == 1 || mode == 4 ? 20 : mode == 3 ? 30 : 10;
        if (armed && !fired && *data == trigger)
        {
            fired = true;
            if (mode == 0 || mode == 1)
            {
                model->set(0, 77);
            }
            else if (mode == 2)
            {
                model->insert(0, 99);
                model->set(1, 77);
            }
            else
            {
                model->remove(0);
                model->set(mode == 3 ? 1 : 0, 77);
            }
            auto selected =
                mode == 1 ? static_pointer_cast<live_role_tile>(rep->item_at(0))
                          : item::tracking_from(&chip);
            observed_value = *selected->value;
            observed_index = *selected->index;
            observed_binding = *selected->doubled;
            observed_count = *rep->count;
            observed_created = created;
        }
    });
    const std::vector<int> expected = mode < 2 ? std::vector<int>{77, 20, 30}
                                      : mode == 2
                                          ? std::vector<int>{99, 77, 20, 30}
                                      : mode == 3 ? std::vector<int>{20, 77}
                                                  : std::vector<int>{77, 30};
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        armed = false;
        rep->set_model(detached);
        model->reset({10, 20, 30});
        created = 0;
        fired = false;
        armed = true;
        rep->set_model(model);
        target->polish_tree();
        CHECK(fired);
        CHECK(observed_value == 77);
        CHECK(observed_index == (mode == 2 || mode == 3 ? 1 : 0));
        CHECK(observed_binding == 154);
        CHECK(observed_count == static_cast<int>(expected.size()));
        CHECK(observed_created == (mode == 0 ? 1 : mode == 3 ? 3 : 2));
        CHECK(created == (mode == 2 ? 4 : 3));
        REQUIRE(*rep->count == static_cast<int>(expected.size()));
        CHECK(target->implicit_width == Approx(136 + 78 * expected.size()));
        for (int i = 0; i < static_cast<int>(expected.size()); ++i)
        {
            auto chip = static_pointer_cast<live_role_tile>(rep->item_at(i));
            REQUIRE(chip);
            CHECK(*chip->index == i);
            CHECK(*chip->value == expected[i]);
            CHECK(*chip->doubled == expected[i] * 2);
            CHECK(chip->x == Approx(72 + 78 * i));
        }
    }
}
} // namespace
TEST_CASE("Repeater updates the active delegate role before model set returns",
          "[repeater][live-model-roles]")
{
    read_during_setup(0);
}
TEST_CASE(
    "Repeater updates previous delegate bindings before model set returns",
    "[repeater][live-model-roles]")
{
    read_during_setup(1);
}
TEST_CASE("Repeater publishes inserted rows and indices during active setup",
          "[repeater][live-model-roles]")
{
    read_during_setup(2);
}
TEST_CASE("Repeater publishes removal before editing the last active row",
          "[repeater][live-model-roles]")
{
    read_during_setup(3);
}
TEST_CASE(
    "Repeater keeps pending rows complete after removing a preceding delegate",
    "[repeater][live-model-roles]")
{
    read_during_setup(4);
}

TEST_CASE("Repeater recovers when outer setup throws after inserting a row",
          "[repeater][live-model-roles]")
{
    trackable<vector_model<int>> model{{10, 20}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    bool inserted = false;
    int calls = 0;
    rep->set_delegate<item>(
        [&](item& child, property<int>&, property<int>& data) {
            ++calls;
            if (!inserted)
            {
                inserted = true;
                model->insert(0, 99);
                throw std::runtime_error("outer setup");
            }
            child.width = static_cast<unit>(*data);
        });
    CHECK_THROWS_AS(rep->set_model(model), std::runtime_error);
    CHECK(calls == 2);
    rep->set_delegate<item>(
        [](item& child, property<int>&, property<int>& data) {
            child.width = static_cast<unit>(*data);
        });
    CHECK(*rep->count == 3);
    for (int i = 0; i < 3; ++i)
    {
        REQUIRE(rep->item_at(i));
        CHECK(rep->item_at(i)->width == Approx(model->at(i)));
    }
}

TEST_CASE("Repeater recovers when inserted delegate setup throws reentrantly",
          "[repeater][live-model-roles]")
{
    trackable<vector_model<int>> model{{10, 20}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    bool inserted = false;
    int calls = 0;
    rep->set_delegate<item>(
        [&](item& child, property<int>&, property<int>& data) {
            ++calls;
            if (*data == 99)
            {
                throw std::runtime_error("inserted setup");
            }
            if (!inserted)
            {
                inserted = true;
                model->append(99);
            }
            child.width = static_cast<unit>(*data);
        });
    CHECK_THROWS_AS(rep->set_model(model), std::runtime_error);
    CHECK(calls == 2);
    rep->set_delegate<item>(
        [](item& child, property<int>&, property<int>& data) {
            child.width = static_cast<unit>(*data);
        });
    CHECK(*rep->count == 3);
    for (int i = 0; i < 3; ++i)
    {
        REQUIRE(rep->item_at(i));
        CHECK(rep->item_at(i)->width == Approx(model->at(i)));
    }
}
