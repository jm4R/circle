#include <circle/accessibility.hpp>
#include <circle/controls/pane.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

pane::pane() : pane{content_type<item>{}} {}

void pane::initialize()
{
    set_focus_scope(true);
    cursor_shape = circle::cursor_shape::arrow_cursor;
    const auto update = [this] {
        update_implicit_size();
        relayout();
    };
    padding.value_changed() += update;
    for (auto* edge :
         {&left_padding, &top_padding, &right_padding, &bottom_padding})
    {
        edge->value_changed() += update;
    }
    width.value_changed() += [this] { relayout(); };
    height.value_changed() += [this] { relayout(); };
    content_children_changed_ =
        content_item_->children_changed.connect([this] { observe_content(); });
    themed_padding_.apply(resolved_theme().horizontal_padding);
    update();
}

void pane::observe_content()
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

void pane::update_implicit_size()
{
    unit content_width{};
    unit content_height{};
    const auto& children = content_item_->children();
    if (children.size() == 1 && children.front())
    {
        content_width = *children.front()->implicit_width;
        content_height = *children.front()->implicit_height;
    }
    implicit_width = std::max(minimum_content_width(), content_width) +
                     left_padding->value_or(*padding) +
                     right_padding->value_or(*padding);
    implicit_height =
        std::max(background_height(),
                 content_height + top_padding->value_or(default_top_padding()) +
                     bottom_padding->value_or(*padding));
}

rect pane::content_area() const
{
    const unit left = left_padding->value_or(*padding);
    const unit top = top_padding->value_or(default_top_padding());
    return {
        left, top,
        std::max(unit{0}, *width - left - right_padding->value_or(*padding)),
        std::max(unit{0}, *height - top - bottom_padding->value_or(*padding))};
}

void pane::relayout()
{
    const auto area = content_area();
    content_item_->x = area.x;
    content_item_->y = area.y;
    content_item_->width = area.width;
    content_item_->height = area.height;
}

void pane::on_theme_changed()
{
    themed_padding_.apply(resolved_theme().horizontal_padding);
    control::on_theme_changed();
    relayout();
}

void pane::on_event(event& ev)
{
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::press)
    {
        if (has_focus_policy(focus_policy, circle::focus_policy::click_focus))
        {
            force_active_focus(circle::focus_reason::mouse);
        }
        ev.pointer.accepted = true;
    }
}

void pane::draw(gfx::context ctx)
{
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                              resolved_theme().window_background);
}

void pane::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::pane;
}

} // namespace circle
