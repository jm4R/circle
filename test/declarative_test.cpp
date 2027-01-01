#include <catch2/catch.hpp>
#include <circle/column_layout.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/separator.hpp>
#include <circle/controls/slider.hpp>
#include <circle/declarative.hpp>
#include <circle/drag_handler.hpp>
#include <circle/image.hpp>
#include <circle/list_view.hpp>
#include <circle/runtime.hpp>
#include <circle/tap_handler.hpp>
#include <circle/text.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>
#include <circle/timer.hpp>

using namespace circle;

namespace {

COMPONENT(circle::list_view<int>, list_panel)
{
    DECLARE(item, declared);
    BODY(list_panel)
    {
        CHILD(item, ordinary)
        {
            obj.width = 10;
        }
        CHILD(item, declared)
        {
            obj.width = 20;
        }
    }
};

COMPONENT(circle::text, text_panel)
{
    BODY(text_panel)
    {
        CHILD(circle::text, caption)
        {
            obj.text = "Caption";
        }
    }
};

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

COMPONENT(item, base_panel)
{
    DECLARE(item, inherited_child);
    BODY(base_panel)
    {
        obj.width = 40;
        CHILD(item, inherited_child)
        {
            obj.width = 12;
        }
    }
};

COMPONENT(base_panel, derived_panel)
{
    DECLARE(item, own_child);
    DECLARE(tap_handler, own_tap);
    BODY(derived_panel)
    {
        obj.height = 60;
        CHILD(item, inherited_child)
        {
            obj.height = 7;
        }
        CHILD(item, own_child)
        {
            CHILD(tap_handler, own_tap)
            {
                obj.enabled = false;
            }
        }
    }
};

COMPONENT(derived_panel, final_panel)
{
    DECLARE(item, final_child);
    BODY(final_panel)
    {
        root->own_child->width = 18;
        CHILD(item, final_child)
        {
            obj.width = 25;
        }
    }
};

COMPONENT(base_panel, declaration_only_panel)
{
    DECLARE(item, unattached_child);
};

} // namespace

TEST_CASE("ListView supports imperative and declarative child construction")
{
    auto list = make_ptr<list_panel>();
    REQUIRE(list->children().size() == 2);
    REQUIRE(*list->declared->width == 20);
    list->add<item>();
    REQUIRE(list->children().size() == 3);
}

TEST_CASE("Qualified text child types remain usable inside text components")
{
    runtime host_runtime;
    auto panel = make_ptr<text_panel>();
    REQUIRE(panel->children().size() == 1);
    auto caption = dynamic_cast<circle::text*>(panel->children().front().get());
    REQUIRE(caption);
    REQUIRE(caption->text == "Caption");
}

TEST_CASE("item::add owns a non-item object constructed with its parent")
{
    auto owner = make_ptr<item>();
    auto tap = owner->add<tap_handler>();
    REQUIRE(tap);
    REQUIRE(tap->parent().get() == owner.get());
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
    REQUIRE(panel->tap->parent().get() == target);
    REQUIRE_FALSE(panel->tap->enabled);

    REQUIRE(panel->drag);
    REQUIRE(panel->drag->parent().get() == target);
    REQUIRE_FALSE(panel->drag->y_axis.enabled);
}

TEST_CASE("COMPONENT inheritance preserves each BODY and DECLARE owner",
          "[dsl-inheritance]")
{
    auto panel = make_ptr<final_panel>();
    static_assert(std::is_same_v<final_panel::component_t, final_panel>);
    REQUIRE(*panel->width == 40);
    REQUIRE(*panel->height == 60);
    REQUIRE(panel->children().size() == 3);
    REQUIRE(*panel->inherited_child->width == 12);
    REQUIRE(*panel->inherited_child->height == 7);
    REQUIRE(panel->inherited_child->parent().get() == panel.get());
    REQUIRE(*panel->own_child->width == 18);
    REQUIRE(panel->own_tap->parent().get() == panel->own_child.get());
    REQUIRE_FALSE(panel->own_tap->enabled);
    auto inherited = item::tracking_from(panel->inherited_child.get());
    auto own = item::tracking_from(panel->own_child.get());
    auto tap = tap_handler::tracking_from(panel->own_tap.get());
    panel.reset();
    REQUIRE_FALSE(inherited);
    REQUIRE_FALSE(own);
    REQUIRE_FALSE(tap);
}

TEST_CASE("Derived COMPONENT supports DECLARE without a new BODY",
          "[dsl-inheritance]")
{
    declaration_only_panel panel;
    REQUIRE(panel.inherited_child);
    REQUIRE(panel.unattached_child);
    REQUIRE(panel.children().size() == 1);
    REQUIRE_FALSE(panel.unattached_child->parent());
}

namespace {
COMPONENT(circle::item, members_after_macros)
{
    DECLARE(circle::item, declared_child);
    circle::property<int> after_declare{1};

    BODY(members_after_macros)
    {
        CHILD(circle::item, declared_child)
        {
            obj.width = 10;
        }
    }

    circle::property<int> after_body{2};
};
} // namespace

TEST_CASE("Component members written after DECLARE and BODY stay public")
{
    auto component = circle::make_ptr<members_after_macros>();
    component->after_declare = 3;
    REQUIRE(*component->after_declare == 3);
    REQUIRE(*component->after_body == 2);
    REQUIRE(*component->declared_child->width == 10);
}

namespace {
COMPONENT(circle::item, child_named_add)
{
    DECLARE(circle::item, add);

    BODY(child_named_add)
    {
        CHILD(circle::item, add)
        {
            obj.width = 5;
        }
        CHILD(circle::item, undeclared)
        {
            obj.width = 7;
        }
    }
};
} // namespace

TEST_CASE("A declared child may be named add")
{
    auto component = circle::make_ptr<child_named_add>();
    REQUIRE(*component->add->width == 5);
    REQUIRE(component->children().size() == 2);
}

namespace {
COMPONENT(item, repeated_panel)
{
    trackable<vector_model<int>> rows{{7}};
    BODY(repeated_panel)
    {
        CHILDREN(root->rows, item)
        {
            obj.width = BIND(model, static_cast<unit>(model));
        };
    }
};
} // namespace

TEST_CASE("CHILDREN deduces the row type from an inline model",
          "[model-lifetime]")
{
    auto panel = make_ptr<repeated_panel>();
    REQUIRE(panel->children().size() == 2);
    auto child = panel->children().back();
    CHECK(*child->width == 7);
    panel->rows->set(0, 12);
    CHECK(*child->width == 12);
}

// An item takes only alignments of the axis; a layout takes all of them.
static_assert(!std::is_assignable_v<decltype(text_item::horizontal_alignment)&,
                                    vertical_alignment>);
static_assert(!std::is_assignable_v<decltype(image::vertical_alignment)&,
                                    layout_alignment>);
static_assert((align_left | align_top | align_baseline) == 0x49u);
static_assert((align_hcenter | align_vcenter) == align_center);

COMPONENT(circle::text, aligned_caption)
{
    BODY(aligned_caption)
    {
        obj.text = "caption";
        obj.horizontal_alignment = align_hcenter;
        obj.layout().alignment = align_right | align_bottom;
    }
};

COMPONENT(separator, upright_line)
{
    BODY(upright_line)
    {
        // The property of the same name does not hide the type here.
        obj.orientation = orientation::vertical;
    }
};

TEST_CASE("Orientation is one type for every control")
{
    trackable<upright_line> line;
    trackable<slider> value;
    trackable<scroll_bar> bar;
    value->orientation = BIND_EQ(line->orientation);
    bar->orientation = BIND_EQ(line->orientation);
    CHECK(*value->orientation == orientation::vertical);
    line->orientation = orientation::horizontal;
    CHECK(*value->orientation == orientation::horizontal);
    CHECK(*bar->orientation == orientation::horizontal);
}

TEST_CASE("Layout alignment flags work unqualified inside text components")
{
    auto row = make_ptr<column_layout>();
    row->width = 300;
    row->height = 100;
    auto caption = row->add<aligned_caption>();
    row->polish_tree();
    REQUIRE(*caption->layout().alignment ==
            (circle::align_right | circle::align_bottom));
    REQUIRE(*caption->x + *caption->width == Approx(300).margin(1));
    REQUIRE(*caption->y + *caption->height == Approx(100).margin(1));
}
