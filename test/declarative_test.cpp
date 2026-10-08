#include <catch2/catch.hpp>
#include <circle/declarative.hpp>
#include <circle/drag_handler.hpp>
#include <circle/runtime.hpp>
#include <circle/tap_handler.hpp>
#include <circle/timer.hpp>

using namespace circle;

namespace {

COMPONENT(item, handler_panel)
{
    DECLARE(tap_handler, tap);

    BODY(handler_panel)
    {
        CHILD(item, target)
        {
            CHILD(tap_handler, tap)
            {
                obj.enabled = false;
            }
            CHILD(drag_handler, drag)
            {
                obj.y_axis.enabled = false;
                root->drag = drag;
            }
        }
    }

public:
    tracking_ptr<drag_handler> drag;
};

} // namespace

TEST_CASE("item::add owns a non-item object constructed with its parent")
{
    auto owner = make_ptr<item>();
    auto tap = owner->add<tap_handler>();
    REQUIRE(tap);
    REQUIRE(tap->parent.get() == owner.get());
    REQUIRE(owner->children().empty());

    owner.reset();
    REQUIRE_FALSE(tap);
}

TEST_CASE("item::add default-constructs an object without a parent constructor")
{
    runtime host;
    auto owner = make_ptr<item>();
    auto tick = owner->add<timer>();
    REQUIRE(tick);
    REQUIRE_FALSE(tick->running);
}

TEST_CASE("CHILD and DECLARE accept pointer handlers")
{
    auto panel = make_ptr<handler_panel>();
    REQUIRE(panel->children().size() == 1);
    auto* target = panel->children().front().get();

    REQUIRE(panel->tap);
    REQUIRE(panel->tap->parent.get() == target);
    REQUIRE_FALSE(panel->tap->enabled);

    REQUIRE(panel->drag);
    REQUIRE(panel->drag->parent.get() == target);
    REQUIRE_FALSE(panel->drag->y_axis.enabled);
}
