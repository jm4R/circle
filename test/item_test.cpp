#include <circle/item.hpp>
#include <circle/row.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("width falls back to implicit_width")
{
    auto it = make_ptr<item>();
    REQUIRE(it->width == 0);

    it->implicit_width = 42;
    REQUIRE(it->width == 42);

    it->implicit_height = 7;
    REQUIRE(it->height == 7);
}

TEST_CASE("explicit width wins over implicit_width")
{
    auto it = make_ptr<item>();
    it->implicit_width = 42;
    it->width = 100;
    REQUIRE(it->width == 100);

    it->implicit_width = 200;
    REQUIRE(it->width == 100);
}

TEST_CASE("anchored width detaches the implicit fallback")
{
    auto parent = make_ptr<item>();
    parent->width = 300;

    auto child = make_ptr<item>();
    parent->add(child);
    child->implicit_width = 42;
    child->anchors.set_left(parent, anchors::left);
    child->anchors.set_right(parent, anchors::right);
    REQUIRE(child->width == 300);

    child->implicit_width = 10;
    REQUIRE(child->width == 300);
}

TEST_CASE("scale defaults to 1 and does not affect layout geometry")
{
    auto it = make_ptr<item>();
    REQUIRE(it->scale == 1.0f);
    REQUIRE(it->rotation == 0.0f);
    REQUIRE(it->transform_origin == item::center);

    it->x = 10;
    it->y = 20;
    it->width = 100;
    it->height = 50;
    it->scale = 2.0f;
    it->rotation = 45.0f;
    it->transform_origin = item::top_left;

    REQUIRE(it->x == 10);
    REQUIRE(it->y == 20);
    REQUIRE(it->width == 100);
    REQUIRE(it->height == 50);
}

TEST_CASE("scale does not affect anchored siblings")
{
    auto parent = make_ptr<item>();
    parent->width = 300;
    parent->height = 100;

    auto a = make_ptr<item>();
    parent->add(a);
    a->width = 50;
    a->height = 50;

    auto b = make_ptr<item>();
    parent->add(b);
    b->width = 50;
    b->anchors.set_left(a, anchors::right);

    a->scale = 3.0f;
    a->rotation = 90.0f;

    REQUIRE(b->x == 50);
}

namespace {
class hit_item : public item
{
public:
    bool is_mouse_target() const override { return true; }
};
} // namespace

TEST_CASE("find_mouse_target accounts for scale and origin")
{
    auto root = make_ptr<item>();
    root->width = 200;
    root->height = 200;

    auto child = make_ptr<hit_item>();
    root->add(child);
    child->x = 50;
    child->y = 50;
    child->width = 20;
    child->height = 20;
    child->transform_origin = item::top_left;
    child->scale = 3.0f;
    // Unscaled box: (50,50)-(70,70). Visual (scaled from top_left): (50,50)-(110,110).

    REQUIRE(root->find_mouse_target(65, 65) == child.get());
    REQUIRE(root->find_mouse_target(100, 100) == child.get());
    REQUIRE(root->find_mouse_target(150, 150) == nullptr);
}

TEST_CASE("find_mouse_target accounts for rotation and origin")
{
    auto root = make_ptr<item>();
    root->width = 200;
    root->height = 200;

    auto child = make_ptr<hit_item>();
    root->add(child);
    child->x = 50;
    child->y = 50;
    child->width = 20;
    child->height = 10;
    child->transform_origin = item::top_left;
    child->rotation = 90.0f;

    REQUIRE(root->find_mouse_target(45, 60) == child.get());
    REQUIRE(root->find_mouse_target(60, 55) == nullptr);
}

TEST_CASE("find_mouse_target composes ancestor scale")
{
    auto root = make_ptr<item>();
    root->width = 300;
    root->height = 300;

    auto parent = make_ptr<item>();
    root->add(parent);
    parent->width = 100;
    parent->height = 100;
    parent->transform_origin = item::top_left;
    parent->scale = 2.0f; // parent visually occupies (0,0)-(200,200)

    auto child = make_ptr<hit_item>();
    parent->add(child);
    child->x = 40;
    child->y = 40;
    child->width = 10;
    child->height = 10;
    // child's box in root space: parent maps (40,40)-(50,50) to (80,80)-(100,100)

    REQUIRE(root->find_mouse_target(90, 90) == child.get());
    REQUIRE(root->find_mouse_target(60, 60) == nullptr);
}

TEST_CASE("polish_tree drains an item rescheduled by an earlier sibling")
{
    class relay_item : public item
    {
    public:
        relay_item* target{};
        int polishes{0};
        void request_polish() { set_polish_needed(); }

    protected:
        void polish() override
        {
            ++polishes;
            if (target)
            {
                target->request_polish();
            }
        }
    };

    auto root = make_ptr<item>();
    auto a = make_ptr<relay_item>();
    auto b = make_ptr<relay_item>();
    b->target = a.get(); // b re-arms a, which polish_subtree() already visited
    root->add(a);
    root->add(b);

    a->request_polish();
    b->request_polish();

    root->polish_tree();

    REQUIRE(b->polishes == 1);
    // Without draining what b rescheduled, a would be stuck needing another
    // whole frame instead of settling within this single polish_tree() call.
    REQUIRE(a->polishes == 2);
}

TEST_CASE("a child measured during polish is accounted for in the same pass")
{
    class measuring_item : public item
    {
    protected:
        void polish() override
        {
            implicit_width = 50;
            implicit_height = 12;
        }

    public:
        measuring_item() { set_polish_needed(); }
    };

    auto r = make_ptr<row>();
    auto a = make_ptr<measuring_item>();
    r->add(a);

    // polish_tree() polishes a before r, so the size a discovers about itself
    // (as text and text_edit do) is already visible to the row.
    r->polish_tree();
    REQUIRE(a->width == 50);
    REQUIRE(r->width == 50);
    REQUIRE(r->height == 12);
}
