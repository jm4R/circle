#include <circle/accessibility.hpp>
#include <circle/controls/group_box.hpp>

#include "private/control_paint.hpp"

namespace circle {

group_box::group_box()
{
    title.value_changed() += [this] {
        update_implicit_size();
        relayout();
        redraw();
    };
}

unit group_box::title_height() const
{
    const auto palette = resolved_theme();
    return detail::label_control_height(*title, palette,
                                        palette.small_control_height);
}

unit group_box::default_top_padding() const
{
    return title->empty() ? *padding
                          : title_height() + resolved_theme().item_spacing / 2;
}

unit group_box::minimum_content_width() const
{
    return detail::measure_text_width(*title, resolved_theme());
}

void group_box::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                              palette.surface);
    frame::draw(ctx);
    if (!title->empty())
    {
        const unit left = left_padding->value_or(*padding);
        const unit right = right_padding->value_or(*padding);
        detail::draw_label_text(ctx, *title, palette.foreground, palette, left,
                                *width - right, 0, title_height());
    }
}

void group_box::describe_accessibility(
    accessible_description& description) const
{
    frame::describe_accessibility(description);
    description.name = *title;
}

} // namespace circle
