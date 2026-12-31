#include <circle/accessibility.hpp>
#include <circle/controls/group_box.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

group_box::group_box() : content_item_{add_internal<item>()}
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    title.value_changed().connect([this] {
        update_implicit_size();
        relayout();
        redraw();
    });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });
    content_children_changed_ =
        content_item_->children_changed.connect([this] { observe_content(); });
    update_implicit_size();
    relayout();
}

void group_box::observe_content()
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

unit group_box::title_height() const
{
    const auto palette = resolved_theme();
    return detail::label_control_height(*title, palette.control_font_size,
                                        palette.small_control_height);
}

unit group_box::content_top() const
{
    const auto palette = resolved_theme();
    // Like Qt's topPadding, the content starts below the title's height.
    return title->empty() ? palette.horizontal_padding
                          : title_height() + palette.item_spacing / 2;
}

void group_box::update_implicit_size()
{
    const auto palette = resolved_theme();
    // Like a QML Pane, a single content child provides the content size.
    unit content_width{};
    unit content_height{};
    const auto& children = content_item_->children();
    if (children.size() == 1 && children.front())
    {
        content_width = *children.front()->implicit_width;
        content_height = *children.front()->implicit_height;
    }
    implicit_width =
        std::max(detail::measure_text_width(*title, palette.control_font_size),
                 content_width) +
        palette.horizontal_padding * 2;
    implicit_height =
        content_top() + content_height + palette.horizontal_padding;
}

void group_box::relayout()
{
    const auto palette = resolved_theme();
    const unit top = content_top();
    content_item_->x = palette.horizontal_padding;
    content_item_->y = top;
    content_item_->width =
        std::max(unit{0}, *width - palette.horizontal_padding * 2);
    content_item_->height =
        std::max(unit{0}, *height - top - palette.horizontal_padding);
}

void group_box::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                              palette.surface);
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius, palette.border_width,
                                palette.border);
    if (!title->empty())
    {
        detail::draw_label_text(
            ctx, *title, palette.foreground, palette.control_font_size,
            palette.horizontal_padding, *width - palette.horizontal_padding, 0,
            title_height());
    }
}

void group_box::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}

void group_box::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::grouping;
    description.name = *title;
}

} // namespace circle
