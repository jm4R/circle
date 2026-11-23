#include <circle/accessibility.hpp>
#include <circle/controls/menu_item.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>

namespace circle {

menu_item::menu_item()
{
    focus_policy = circle::focus_policy::no_focus;
    shortcut.value_changed().connect([this] {
        update_implicit_size();
        redraw();
    });
    update_implicit_size();
}

void menu_item::update_implicit_size()
{
    const auto palette = resolved_theme();
    const unit text_width =
        detail::measure_text_width(label_text(), palette.control_font_size);
    // Matches draw(): check indicator, label, a gap and the shortcut.
    const unit indicator_width = palette.horizontal_padding + 12;
    const unit shortcut_width =
        shortcut->empty() ? unit{0}
                          : palette.horizontal_padding * 2 +
                                detail::measure_text_width(
                                    *shortcut, palette.control_font_size);
    implicit_width =
        std::max(unit{120}, indicator_width + palette.horizontal_padding * 2 +
                                text_width + shortcut_width);
    implicit_height = palette.popup_item_height;
}

void menu_item::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    if (pressed)
    {
        detail::fill_rounded_rect(ctx, 2, 1, *width - 4, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_pressed);
    }
    else if (hovered || (active_focus && active))
    {
        detail::fill_rounded_rect(ctx, 2, 1, *width - 4, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_hovered);
    }

    const color ink = active ? palette.foreground : palette.foreground_disabled;
    const float indicator_width = palette.horizontal_padding + 12;
    if (checkable && checked && ctx.canvas)
    {
        const float x =
            palette.horizontal_padding / 2 + (indicator_width - 12) / 2;
        const float y = (*height - 12) / 2;
        SkPathBuilder builder;
        builder.moveTo(x + 1, y + 6);
        builder.lineTo(x + 4.5f, y + 9.5f);
        builder.lineTo(x + 11, y + 2);
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        paint.setStrokeWidth(2);
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        ctx.canvas->drawPath(builder.detach(), paint);
    }
    detail::draw_left_text(ctx, label_text(), ink, palette.control_font_size,
                           indicator_width + palette.horizontal_padding, 0,
                           *height,
                           detail::text_underline{mnemonic_range().first,
                                                  mnemonic_range().second});
    if (!shortcut->empty())
    {
        detail::draw_right_text(
            ctx, *shortcut, palette.foreground_muted, palette.control_font_size,
            *width - palette.horizontal_padding, 0, *height);
    }
}

void menu_item::describe_accessibility(
    accessible_description& description) const
{
    abstract_button::describe_accessibility(description);
    description.role = accessible_role::menu_item;
}

bool menu_item::accepts_click_key(key_code key) const
{
    return key == key_code::space || key == key_code::return_key ||
           key == key_code::return2 || key == key_code::keypad_enter;
}

} // namespace circle
