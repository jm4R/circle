#include <circle/accessibility.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/controls/tool_button.hpp>
#include <circle/controls/tool_separator.hpp>
#include <circle/row_layout.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

class probe_tool_bar : public tool_bar
{
public:
    using tool_bar::resolved_theme;
};

} // namespace

TEST_CASE("ToolBar has the Basic defaults")
{
    trackable<probe_tool_bar> bar;
    REQUIRE(bar->position == tool_bar::header);
    REQUIRE(bar->focus_policy == focus_policy::no_focus);
    REQUIRE(bar->implicit_width == 0.0f);
    REQUIRE(bar->implicit_height == bar->resolved_theme().control_height);
    // Like a Pane, it keeps presses from reaching items underneath.
    REQUIRE(bar->is_mouse_target());

    accessible_description description;
    bar->describe_accessibility(description);
    REQUIRE(description.role == accessible_role::tool_bar);

    bar->position = tool_bar::footer;
    REQUIRE(bar->position == tool_bar::footer);
}

TEST_CASE("ToolBar content item fills the bar without padding")
{
    trackable<tool_bar> bar;
    bar->width = 300;
    bar->height = 48;
    REQUIRE(bar->content_item()->x == 0.0f);
    REQUIRE(bar->content_item()->y == 0.0f);
    REQUIRE(bar->content_item()->width == 300.0f);
    REQUIRE(bar->content_item()->height == 48.0f);
}

TEST_CASE("ToolBar content item does not get a negative size")
{
    // Qt 6.10.3: the content item of a ToolBar is availableWidth x
    // availableHeight, never negative, so a RowLayout filling it is still
    // arranged when the bar is narrower than zero.
    trackable<tool_bar> bar;
    auto row = bar->content_item()->add<row_layout>();
    row->anchors.fill(bar->content_item());
    auto spacer = row->add<item>();
    spacer->layout().fill_width = true;
    bar->width = 120;
    bar->polish_tree();
    REQUIRE(spacer->width == 120.0f);

    bar->width = -30;
    bar->height = -5;
    bar->polish_tree();
    REQUIRE(bar->content_item()->width == 0.0f);
    REQUIRE(bar->content_item()->height == 0.0f);
    REQUIRE(spacer->width == 0.0f);
}

TEST_CASE("ToolBar lays out a row of tool buttons and separators like Qt")
{
    trackable<tool_bar> bar;
    auto row = bar->content_item()->add<row_layout>();
    row->anchors.fill(bar->content_item());
    auto first = row->add<tool_button>();
    auto divider = row->add<tool_separator>();
    auto second = row->add<tool_button>();
    const unit button_size = *first->implicit_width;
    bar->polish_tree();

    REQUIRE(bar->implicit_width == button_size * 2 + 13 + 5 * 2);
    REQUIRE(bar->implicit_height == std::max(button_size, unit{34}));

    bar->width = *bar->implicit_width;
    bar->height = *bar->implicit_height;
    bar->polish_tree();
    REQUIRE(first->x == 0.0f);
    REQUIRE(divider->x == button_size + 5);
    REQUIRE(divider->width == 13.0f);
    REQUIRE(second->x == button_size + 5 + 13 + 5);

    second->text = "A much longer tool button label";
    bar->polish_tree();
    REQUIRE(bar->implicit_width > button_size * 2 + 13 + 5 * 2);
}

TEST_CASE("ToolBar implicit size ignores several content children")
{
    trackable<tool_bar> bar;
    bar->content_item()->add<tool_button>();
    bar->content_item()->add<tool_button>();
    REQUIRE(bar->implicit_width == 0.0f);
}

TEST_CASE("ToolSeparator has the Basic metrics in both orientations")
{
    trackable<tool_separator> value;
    REQUIRE(value->orientation == tool_separator::vertical);
    REQUIRE(value->implicit_width == 13.0f);
    REQUIRE(value->implicit_height == 34.0f);
    REQUIRE_FALSE(value->is_mouse_target());

    accessible_description description;
    value->describe_accessibility(description);
    REQUIRE(description.role == accessible_role::separator);

    value->orientation = tool_separator::horizontal;
    REQUIRE(value->implicit_width == 34.0f);
    REQUIRE(value->implicit_height == 13.0f);
}
