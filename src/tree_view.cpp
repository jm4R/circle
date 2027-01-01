#include <circle/tree_view.hpp>

#include <circle/accessibility.hpp>
#include <circle/theme.hpp>

#include "private/control_paint.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>

#include <algorithm>

namespace circle {

namespace {
constexpr unit margin = 4;
}

tree_view_delegate::tree_view_delegate()
{
    redraw_on(text, is_tree_node, depth, expanded, has_children, highlighted,
              indentation);
    const auto resize = [this] { update_implicit_size(); };
    text.value_changed() += resize;
    is_tree_node.value_changed() += resize;
    depth.value_changed() += resize;
    indentation.value_changed() += resize;
    update_implicit_size();
}

void tree_view_delegate::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::static_text;
    description.name = *text;
}

unit tree_view_delegate::text_start() const
{
    // Leaves are in line with the rows that have an arrow.
    return is_tree_node
               ? margin + *indentation * static_cast<unit>(*depth + 1) + margin
               : resolved_theme().item_spacing;
}

void tree_view_delegate::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = text_start() + detail::measure_text_width(*text, palette) +
                     palette.item_spacing;
    implicit_height =
        detail::label_control_height(*text, palette, palette.popup_item_height);
}

void tree_view_delegate::on_theme_changed()
{
    update_implicit_size();
    redraw();
}

void tree_view_delegate::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                              highlighted ? palette.selection
                                          : palette.surface);
    const auto ink =
        *enabled ? palette.foreground : palette.foreground_disabled;
    const unit start = text_start();
    detail::draw_elided_text(
        ctx, *text, ink, palette, start, 0,
        std::max(unit{0}, *width - start - palette.item_spacing), *height, 0);
    if (!ctx.canvas || !is_tree_node || !has_children)
    {
        return;
    }
    const unit x = margin + *indentation * (static_cast<unit>(*depth) + 0.5f);
    const unit y = *height / 2;
    SkPathBuilder arrow;
    if (expanded)
    {
        arrow.moveTo(x - 4, y - 2);
        arrow.lineTo(x, y + 2);
        arrow.lineTo(x + 4, y - 2);
    }
    else
    {
        arrow.moveTo(x - 2, y - 4);
        arrow.lineTo(x + 2, y);
        arrow.lineTo(x - 2, y + 4);
    }
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(1.5f);
    paint.setStrokeCap(SkPaint::kRound_Cap);
    paint.setStrokeJoin(SkPaint::kRound_Join);
    paint.setColor(detail::sk_color(ink, ctx.opacity));
    ctx.canvas->drawPath(arrow.detach(), paint);
}

} // namespace circle
