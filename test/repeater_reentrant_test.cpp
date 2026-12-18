#include <catch2/catch.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
class repeat_tile : public item
{
public:
    property<int> model_index{-1}, value{0};
    repeat_tile()
    {
        width = 70;
        height = 52;
    }
};
void mutate_during_creation(int mode)
{
    runtime host;
    trackable<vector_model<int>> model, detached;
    scene view{600, 200};
    int created = 0;
    bool armed = false, fired = false;
    auto line = view.content_item()->add<row>();
    line->spacing = 8;
    auto head = line->add<rectangle>();
    head->width = 64;
    head->height = 52;
    auto rep = line->add<repeater<int>>();
    rep->set_target(line);
    auto tail = line->add<rectangle>();
    tail->width = 64;
    tail->height = 52;
    rep->set_delegate<repeat_tile>(
        [&](repeat_tile& tile, property<int>& index, property<int>& data) {
            tile.model_index = BIND_EQ(index);
            tile.value = BIND_EQ(data);
            ++created;
            if (armed && !fired && *data == 10)
            {
                fired = true;
                switch (mode)
                {
                case 0:
                    model->append(99);
                    break;
                case 1:
                    model->insert(0, 99);
                    break;
                case 2:
                    model->remove(1);
                    break;
                default:
                    model->reset({70, 80});
                    break;
                }
            }
        });
    const std::vector<int> expected =
        mode == 0   ? std::vector<int>{10, 20, 30, 99}
        : mode == 1 ? std::vector<int>{99, 10, 20, 30}
        : mode == 2 ? std::vector<int>{10, 30}
                    : std::vector<int>{70, 80};
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        armed = false;
        rep->set_model(detached);
        model->reset({10, 20, 30});
        created = 0;
        fired = false;
        armed = true;
        rep->set_model(model);
        line->polish_tree();
        CHECK(fired);
        CHECK(model->size() == static_cast<int>(expected.size()));
        REQUIRE(*rep->count == static_cast<int>(expected.size()));
        CHECK(created == (mode < 2 ? 4 : mode == 2 ? 2 : 3));
        CHECK(line->implicit_width == Approx(136 + 78 * expected.size()));
        CHECK(tail->x == Approx(72 + 78 * expected.size()));
        for (int i = 0; i < static_cast<int>(expected.size()); ++i)
        {
            auto tile = static_pointer_cast<repeat_tile>(rep->item_at(i));
            REQUIRE(tile);
            CHECK(*tile->model_index == i);
            CHECK(*tile->value == expected[i]);
            CHECK(tile->x == Approx(72 + 78 * i));
            CHECK(tile->y == Approx(0));
            CHECK(tile->width == Approx(70));
            CHECK(tile->height == Approx(52));
        }
    }
}
} // namespace
TEST_CASE("Repeater appends rows while creating a delegate",
          "[repeater][reentrant-model]")
{
    mutate_during_creation(0);
}
TEST_CASE("Repeater prepends rows while creating a delegate",
          "[repeater][reentrant-model]")
{
    mutate_during_creation(1);
}
TEST_CASE("Repeater removes a pending delegate while creating another",
          "[repeater][reentrant-model]")
{
    mutate_during_creation(2);
}
TEST_CASE("Repeater resets its model while creating a delegate",
          "[repeater][reentrant-model]")
{
    mutate_during_creation(3);
}

TEST_CASE(
    "Repeater preserves remaining delegate identities for incremental changes",
    "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> model{{10, 20, 30}};
    auto target = make_ptr<row>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    int created = 0;
    rep->set_delegate<repeat_tile>(
        [&](repeat_tile& tile, property<int>& index, property<int>& data) {
            ++created;
            tile.model_index = BIND_EQ(index);
            tile.value = BIND_EQ(data);
        });
    rep->set_model(model);
    auto first = rep->item_at(0);
    auto second = static_pointer_cast<repeat_tile>(rep->item_at(1));
    model->insert(1, 15);
    CHECK(created == 4);
    CHECK(rep->item_at(0) == first);
    CHECK(rep->item_at(2) == second);
    CHECK(*second->model_index == 2);
    model->remove(0);
    CHECK_FALSE(first);
    CHECK(rep->item_at(1) == second);
    CHECK(*second->model_index == 1);
    model->set(1, 200);
    CHECK(rep->item_at(1) == second);
    CHECK(*second->value == 200);
    CHECK(created == 4);
    model->reset({7});
    CHECK_FALSE(second);
    CHECK(created == 5);
    CHECK(*rep->count == 1);
}

TEST_CASE(
    "Repeater disconnects its previous model when another model is assigned",
    "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> first{{1}}, second{{2, 3}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    int created = 0;
    rep->set_delegate<item>(
        [&](item&, property<int>&, property<int>&) { ++created; });
    rep->set_model(first);
    rep->set_model(second);
    auto original = rep->item_at(0);
    first->append(9);
    first->clear();
    CHECK(*rep->count == 2);
    CHECK(created == 3);
    CHECK(rep->item_at(0) == original);
    second->append(4);
    CHECK(*rep->count == 3);
    CHECK(created == 4);
    CHECK(rep->item_at(0) == original);
}

TEST_CASE(
    "A model may outlive its repeater without retaining delegate callbacks",
    "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> model{{1, 2, 3}};
    auto target = make_ptr<item>();
    auto rep = make_ptr<repeater<int>>();
    target->add(object::tracking_from(rep.get()));
    rep->set_target(target);
    int created = 0;
    rep->set_delegate<item>(
        [&](item&, property<int>&, property<int>&) { ++created; });
    rep->set_model(model);
    rep = nullptr;
    model->append(4);
    model->set(0, 5);
    model->clear();
    target->polish_tree();
    CHECK(created == 3);
    CHECK(target->children().empty());
}

TEST_CASE("A delegate may destroy its repeater during setup",
          "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> model{{10, 20, 30}};
    auto target = make_ptr<item>();
    auto rep = make_ptr<repeater<int>>();
    target->add(object::tracking_from(rep.get()));
    rep->set_target(target);
    int created = 0;
    rep->set_delegate<item>(
        [&](item& child, property<int>&, property<int>& data) {
            ++created;
            rep = nullptr;
            child.width = *data;
        });
    rep->set_model(model);
    CHECK_FALSE(rep);
    CHECK(created == 1);
    model->append(4);
    target->polish_tree();
    CHECK(created == 1);
    CHECK(target->children().empty());
}

TEST_CASE("Repeater waits for a delegate before publishing model rows",
          "[repeater][repeater-ownership]")
{
    class counting_model : public vector_model<int>
    {
    public:
        counting_model() : vector_model<int>({1, 2}) {}
        mutable int reads{};
        const int& at(int index) const override
        {
            ++reads;
            return vector_model<int>::at(index);
        }
    };
    trackable<counting_model> model;
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    rep->set_model(model);
    property<int> count = BIND_EQ(rep->count);
    CHECK(*count == 0);
    CHECK_FALSE(rep->item_at(0));
    model->append(4);
    CHECK(*count == 0);
    model->remove(2);
    CHECK(*count == 0);
    model->clear();
    CHECK(*count == 0);
    model->reset({1, 2});
    CHECK(*count == 0);
    model->set(0, 3);
    CHECK(model->reads == 0);
    rep->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    CHECK(*count == 2);
    CHECK(*rep->count == 2);
    CHECK(rep->item_at(0));
    CHECK(rep->item_at(1));
    CHECK(model->reads == 2);
    model->append(4);
    CHECK(*count == 3);
    model->remove(2);
    CHECK(*count == 2);
    model->clear();
    CHECK(*rep->count == 0);
    CHECK_FALSE(rep->item_at(0));
}

TEST_CASE("Repeater preserves mutable delegate state between model changes",
          "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> model{{1, 2}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    rep->set_delegate<item>(
        [generation = 0](item& child, property<int>&, property<int>&) mutable {
            child.width = static_cast<unit>(++generation);
        });
    rep->set_model(model);
    CHECK(rep->item_at(0)->width == Approx(1));
    CHECK(rep->item_at(1)->width == Approx(2));
    model->append(3);
    CHECK(rep->item_at(2)->width == Approx(3));
    model->reset({4});
    CHECK(rep->item_at(0)->width == Approx(4));
}

TEST_CASE("Repeater handles packed boolean model values",
          "[repeater][repeater-ownership]")
{
    trackable<vector_model<bool>> model{{true, false}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<bool>>();
    rep->set_target(target);
    rep->set_delegate<item>(
        [](item& child, property<int>&, property<bool>& data) {
            child.width = BIND((data, value), value ? 20.f : 10.f);
        });
    rep->set_model(model);
    CHECK(rep->item_at(0)->width == Approx(20));
    CHECK(rep->item_at(1)->width == Approx(10));
    model->set(0, false);
    CHECK(rep->item_at(0)->width == Approx(10));
    model->append(true);
    CHECK(rep->item_at(2)->width == Approx(20));
    model->remove(1);
    CHECK(*rep->count == 2);
    CHECK(rep->item_at(1)->width == Approx(20));
}

namespace {
struct copy_only_row
{
    int value{};
    copy_only_row() = default;
    copy_only_row(const copy_only_row&) = default;
    copy_only_row& operator=(const copy_only_row&) = default;
    bool operator==(const copy_only_row& other) const
    {
        return value == other.value;
    }
    bool operator!=(const copy_only_row& other) const
    {
        return !(*this == other);
    }
};
class copy_only_model : public list_model<copy_only_row>
{
public:
    copy_only_row rows[2];
    int size() const override { return 2; }
    const copy_only_row& at(int i) const override { return rows[i]; }
};
} // namespace
TEST_CASE("Repeater snapshots preserve support for copy-only model rows",
          "[repeater][repeater-ownership]")
{
    trackable<copy_only_model> model;
    model->rows[0].value = 10;
    model->rows[1].value = 20;
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<copy_only_row>>();
    rep->set_target(target);
    rep->set_delegate<item>(
        [](item& child, property<int>&, property<copy_only_row>& data) {
            child.width = BIND((data, row), static_cast<unit>(row.value));
        });
    rep->set_model(model);
    CHECK(*rep->count == 2);
    CHECK(rep->item_at(0)->width == Approx(10));
    CHECK(rep->item_at(1)->width == Approx(20));
    model->rows[0].value = 30;
    model->data_changed(0, 0);
    CHECK(rep->item_at(0)->width == Approx(30));
}

TEST_CASE("Repeater may replace its delegate during active setup",
          "[repeater][repeater-ownership]")
{
    trackable<vector_model<int>> model{{10, 20}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    int original_created = 0, replacement_created = 0;
    rep->set_delegate<item>([&](item&, property<int>&, property<int>&) {
        ++original_created;
        rep->set_delegate<item>(
            [&](item& child, property<int>&, property<int>& data) {
                ++replacement_created;
                child.width = BIND((data, value), static_cast<unit>(value * 2));
            });
    });
    rep->set_model(model);
    CHECK(original_created == 1);
    CHECK(replacement_created == 2);
    CHECK(*rep->count == 2);
    CHECK(rep->item_at(0)->width == Approx(20));
    CHECK(rep->item_at(1)->width == Approx(40));
    model->append(30);
    CHECK(replacement_created == 3);
    CHECK(*rep->count == 3);
    CHECK(rep->item_at(2)->width == Approx(60));
}

TEST_CASE("Repeaters detach independently from a shared model",
          "[model-lifetime]")
{
    auto target = make_ptr<row>();
    auto first = target->add<repeater<int>>();
    auto second = target->add<repeater<int>>();
    trackable<vector_model<int>> replacement;
    replacement->append(9);
    item_ptr delegate;
    {
        trackable<vector_model<int>> rows{{1, 2}};
        for (auto rep : {first, second})
        {
            rep->set_target(target);
            rep->set_delegate<item>(
                [](item&, property<int>&, property<int>&) {});
            rep->set_model(rows);
            REQUIRE(*rep->count == 2);
        }
        delegate = first->item_at(0);
        second->set_model(replacement);
    }
    CHECK_FALSE(delegate);
    CHECK(*first->count == 0);
    CHECK_FALSE(first->item_at(0));
    first->set_delegate<item>([](item&, property<int>&, property<int>&) {
        FAIL("Detached repeater created a delegate");
    });
    CHECK(*first->count == 0);
    CHECK(*second->count == 1);
    second->set_model(nullptr);
    replacement->append(10);
    CHECK(*second->count == 0);
}

TEST_CASE("Repeater discards pending delegates when setup destroys the model",
          "[model-lifetime]")
{
    auto rows = make_ptr<vector_model<int>>(std::vector<int>{1, 2, 3});
    auto target = make_ptr<row>();
    auto rep = target->add<repeater<int>>();
    rep->set_target(target);
    int created = 0;
    rep->set_delegate<item>([&](item&, property<int>&, property<int>&) {
        ++created;
        rows.reset();
    });
    rep->set_model(rows);
    CHECK(created == 1);
    CHECK(*rep->count == 0);
    CHECK_FALSE(rep->item_at(0));
}
