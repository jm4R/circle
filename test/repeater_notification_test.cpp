#include <catch2/catch.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
using namespace circle;
namespace {
class notify_tile : public item
{
public:
    property<int> index{-1}, value{0}, doubled{0};
    notify_tile()
    {
        width = 70;
        height = 52;
        doubled = BIND((value, v), v * 2);
    }
};
void nested_notification(int mode)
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
    bool armed = false, fired = false;
    int created = 0, observed_value = -1, observed_index = -1,
        observed_binding = -1, observed_count = -1, observed_created = -1,
        observed_caller = -1, observed_model = -1;
    auto react = [&](notify_tile& caller, bool binding) {
        if (!armed || fired || binding != (mode == 1) ||
            *caller.index != (mode == 3 ? 1 : 0) || *caller.value != 33)
        {
            return;
        }
        fired = true;
        int selected_index = 1;
        if (mode < 2)
        {
            model->set(1, 77);
        }
        else if (mode == 2)
        {
            model->insert(0, 99);
            model->set(3, 77);
            selected_index = 3;
        }
        else
        {
            model->remove(0);
            model->set(1, 77);
        }
        auto selected =
            static_pointer_cast<notify_tile>(rep->item_at(selected_index));
        observed_value = selected ? *selected->value : -1;
        observed_index = selected ? *selected->index : -1;
        observed_binding = selected ? *selected->doubled : -1;
        observed_count = *rep->count;
        observed_created = created;
        observed_caller = *caller.index;
        observed_model = model->at(selected_index);
    };
    rep->set_delegate<notify_tile>(
        [&](notify_tile& chip, property<int>& index, property<int>& data) {
            chip.index = BIND_EQ(index);
            chip.value = BIND_EQ(data);
            ++created;
            auto weak = object::tracking_from(&chip);
            chip.value.value_changed() += [&, weak](int) mutable {
                if (weak)
                {
                    react(*weak, false);
                }
            };
            chip.doubled.value_changed() += [&, weak](int) mutable {
                if (weak)
                {
                    react(*weak, true);
                }
            };
        });
    const auto expected = mode < 2    ? std::vector<int>{33, 77, 30}
                          : mode == 2 ? std::vector<int>{99, 33, 20, 77}
                                      : std::vector<int>{33, 77};
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        armed = false;
        rep->set_model(detached);
        model->reset({10, 20, 30});
        created = 0;
        fired = false;
        rep->set_model(model);
        armed = true;
        model->set(mode == 3 ? 1 : 0, 33);
        target->polish_tree();
        CHECK(fired);
        CHECK(observed_value == 77);
        CHECK(observed_index == (mode == 2 ? 3 : 1));
        CHECK(observed_binding == 154);
        CHECK(observed_count == static_cast<int>(expected.size()));
        CHECK(observed_created == (mode == 2 ? 4 : 3));
        CHECK(observed_caller == (mode == 2 ? 1 : 0));
        CHECK(observed_model == 77);
        REQUIRE(*rep->count == static_cast<int>(expected.size()));
        CHECK(created == (mode == 2 ? 4 : 3));
        CHECK(target->implicit_width == Approx(136 + 78 * expected.size()));
        for (int i = 0; i < static_cast<int>(expected.size()); ++i)
        {
            auto chip = static_pointer_cast<notify_tile>(rep->item_at(i));
            REQUIRE(chip);
            CHECK(*chip->index == i);
            CHECK(*chip->value == expected[i]);
            CHECK(*chip->doubled == expected[i] * 2);
            CHECK(chip->x == Approx(72 + 78 * i));
        }
    }
}
} // namespace
TEST_CASE("Repeater exposes edits made from role notifications immediately",
          "[repeater][nested-model-notification]")
{
    nested_notification(0);
}
TEST_CASE("Repeater exposes edits made from derived binding notifications "
          "immediately",
          "[repeater][nested-model-notification]")
{
    nested_notification(1);
}
TEST_CASE("Repeater exposes inserted rows inside role notifications",
          "[repeater][nested-model-notification]")
{
    nested_notification(2);
}
TEST_CASE("Repeater exposes removals inside role notifications",
          "[repeater][nested-model-notification]")
{
    nested_notification(3);
}

namespace {
class range_model : public vector_model<int>
{
public:
    range_model() : vector_model<int>({10, 20, 30}) {}
    void update_all()
    {
        this->row(0) = 33;
        this->row(1) = 44;
        this->row(2) = 55;
        data_changed(0, 2);
    }
};
void nested_range_update(int mode)
{
    trackable<range_model> model;
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    bool armed = false, fired = false, chained = false;
    int observed = -1, binding = -1, chain = -1;
    rep->set_delegate<notify_tile>([&](notify_tile& chip, property<int>& index,
                                       property<int>& data) {
        chip.index = BIND_EQ(index);
        chip.value = BIND_EQ(data);
        auto weak = object::tracking_from(&chip);
        chip.value.value_changed() += [&, weak](int value) mutable {
            if (!weak || !armed)
            {
                return;
            }
            if (*weak->index == 0 && value == 33 && !fired)
            {
                fired = true;
                int selected = 1;
                if (mode == 3)
                {
                    model->insert(0, 99);
                    model->set(2, 77);
                    selected = 2;
                }
                else if (mode == 4)
                {
                    model->remove(1);
                    model->set(1, 77);
                }
                else
                {
                    model->set(1, mode == 1 ? 20 : 77);
                }
                auto item =
                    static_pointer_cast<notify_tile>(rep->item_at(selected));
                observed = item ? *item->value : -1;
                binding = item ? *item->doubled : -1;
            }
            if (mode == 2 && *weak->index == 1 && value == 77 && !chained)
            {
                chained = true;
                model->set(2, 88);
                chain =
                    *static_pointer_cast<notify_tile>(rep->item_at(2))->value;
            }
        };
    });
    rep->set_model(model);
    armed = true;
    model->update_all();
    CHECK(fired);
    CHECK(observed == (mode == 1 ? 20 : 77));
    CHECK(binding == (mode == 1 ? 40 : 154));
    CHECK(chain == (mode == 2 ? 88 : -1));
    const auto expected = mode == 0   ? std::vector<int>{33, 77, 55}
                          : mode == 1 ? std::vector<int>{33, 20, 55}
                          : mode == 2 ? std::vector<int>{33, 77, 88}
                          : mode == 3 ? std::vector<int>{99, 33, 77, 55}
                                      : std::vector<int>{33, 77};
    CHECK(model->data() == expected);
    REQUIRE(*rep->count == static_cast<int>(expected.size()));
    for (int i = 0; i < static_cast<int>(expected.size()); ++i)
    {
        auto item = static_pointer_cast<notify_tile>(rep->item_at(i));
        REQUIRE(item);
        CHECK(*item->index == i);
        CHECK(*item->value == expected[i]);
        CHECK(*item->doubled == expected[i] * 2);
    }
}
} // namespace
TEST_CASE(
    "Repeater preserves newer role writes during an outer range notification",
    "[repeater][nested-model-notification]")
{
    nested_range_update(0);
}
TEST_CASE(
    "Repeater preserves a newer write equal to the previous delegate value",
    "[repeater][nested-model-notification]")
{
    nested_range_update(1);
}
TEST_CASE(
    "Repeater preserves chained writes during an outer range notification",
    "[repeater][nested-model-notification]")
{
    nested_range_update(2);
}
TEST_CASE("Repeater tracks row identities when range callbacks insert rows",
          "[repeater][nested-model-notification]")
{
    nested_range_update(3);
}
TEST_CASE("Repeater tracks row identities when range callbacks remove rows",
          "[repeater][nested-model-notification]")
{
    nested_range_update(4);
}

TEST_CASE("Repeater resolves queued role targets after a deferred model reset",
          "[repeater][nested-model-notification]")
{
    trackable<vector_model<int>> model{{10, 20, 30}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    bool armed = true, fired = false;
    target->children_changed += [&] {
        if (armed && !fired && rep->item_at(0))
        {
            fired = true;
            model->reset({70, 80});
            model->set(1, 77);
        }
    };
    rep->set_delegate<notify_tile>(
        [](notify_tile& chip, property<int>& index, property<int>& data) {
            chip.index = BIND_EQ(index);
            chip.value = BIND_EQ(data);
        });
    rep->set_model(model);
    CHECK(fired);
    REQUIRE(*rep->count == 2);
    CHECK(*static_pointer_cast<notify_tile>(rep->item_at(0))->value == 70);
    CHECK(*static_pointer_cast<notify_tile>(rep->item_at(1))->value == 77);
}

TEST_CASE("Repeater finishes dirty index updates before nested index callbacks "
          "return",
          "[repeater][nested-model-notification]")
{
    trackable<vector_model<int>> model{{10, 20, 30, 40}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    rep->set_delegate<notify_tile>(
        [](notify_tile& chip, property<int>& index, property<int>& data) {
            chip.index = BIND_EQ(index);
            chip.value = BIND_EQ(data);
        });
    rep->set_model(model);
    bool fired = false;
    std::vector<int> indices;
    auto second = static_pointer_cast<notify_tile>(rep->item_at(1));
    second->index.value_changed() += [&](int index) {
        if (!fired && index == 0)
        {
            fired = true;
            model->append(99);
            for (int i = 0; i < *rep->count; ++i)
            {
                indices.push_back(
                    *static_pointer_cast<notify_tile>(rep->item_at(i))->index);
            }
        }
    };
    model->remove(0);
    CHECK(fired);
    CHECK(indices == std::vector<int>{0, 1, 2, 3});
    CHECK(*rep->count == 4);
    CHECK(model->data() == std::vector<int>{20, 30, 40, 99});
}

TEST_CASE(
    "A role callback may destroy its repeater during a range notification",
    "[repeater][nested-model-notification]")
{
    trackable<range_model> model;
    auto target = make_ptr<item>();
    auto rep = make_ptr<repeater<int>>();
    target->add(object::tracking_from(rep.get()));
    rep->set_target(target);
    bool armed = false;
    int calls = 0;
    rep->set_delegate<notify_tile>(
        [&](notify_tile& chip, property<int>& index, property<int>& data) {
            chip.index = BIND_EQ(index);
            chip.value = BIND_EQ(data);
            chip.value.value_changed() += [&](int value) {
                if (armed && value == 33)
                {
                    ++calls;
                    rep = nullptr;
                }
            };
        });
    rep->set_model(model);
    armed = true;
    model->update_all();
    CHECK_FALSE(rep);
    CHECK(calls == 1);
    model->set(1, 99);
    target->polish_tree();
    CHECK(calls == 1);
    CHECK(target->children().empty());
}

TEST_CASE("vector_model updates a row in place and tells its views")
{
    struct person
    {
        std::string name;
        int age{};
    };
    trackable<vector_model<person>> model{
        std::vector<person>{{"Ann", 1}, {"Bob", 2}}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<person>>();
    rep->set_target(target);
    std::vector<int> ages;
    rep->set_delegate<item>([&](item&, property<int>&, property<person>& data) {
        data.value_changed().connect(
            [&](const auto& value) { ages.push_back(value->age); });
    });
    rep->set_model(model);
    ages.clear();
    model->update(1, [](person& row) { ++row.age; });
    CHECK(model->at(1).age == 3);
    CHECK(ages == std::vector<int>{3});

    trackable<vector_model<bool>> flags{std::vector<bool>{true}};
    flags->update(0, [](bool& row) { row = !row; });
    CHECK_FALSE(flags->at(0));
}
