#include <circle/accessibility.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/reactive/bind.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

tool_bar::tool_bar() : content_item_{add_internal<item>()}
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    // Like a Control's availableWidth/availableHeight, never negative.
    content_item_->width = BIND((width, value), std::max(unit{0}, value));
    content_item_->height = BIND((height, value), std::max(unit{0}, value));
    content_children_changed_ =
        content_item_->children_changed.connect([this] { observe_content(); });
    update_implicit_size();
}

void tool_bar::observe_content()
{
    content_width_changed_.disconnect();
    content_height_changed_.disconnect();
    const auto& children = content_item_->children();
    if (children.size() == 1 && children.front())
    {
        auto update = [this] { update_implicit_size(); };
        content_width_changed_ =
            children.front()->implicit_width.value_changed().connect(update);
        content_height_changed_ =
            children.front()->implicit_height.value_changed().connect(update);
    }
    update_implicit_size();
}

void tool_bar::update_implicit_size()
{
    unit content_width{};
    unit content_height{};
    const auto& children = content_item_->children();
    if (children.size() == 1 && children.front())
    {
        content_width = *children.front()->implicit_width;
        content_height = *children.front()->implicit_height;
    }
    // The Basic background has an implicit height only, that of a
    // tool_button.
    implicit_width = content_width;
    implicit_height = std::max(resolved_theme().control_height, content_height);
}

void tool_bar::draw(gfx::context ctx)
{
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                              resolved_theme().surface);
}

void tool_bar::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::tool_bar;
}

} // namespace circle
