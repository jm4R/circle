#include <circle/accessibility.hpp>
#include <circle/controls/menu.hpp>

#include "private/apple_keys.hpp"
#include "private/control_paint.hpp"

#include <algorithm>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>

namespace circle {
namespace {

// Keeps the Basic style's 24-pixel icon within the theme's item height.
constexpr unit content_vertical_padding = 4;

} // namespace

class menu_item::sub_menu_arrow : public item
{
public:
    explicit sub_menu_arrow(menu_item& owner) : owner_{tracking_from(&owner)}
    {
        width = 8;
        height = 10;
        visible = BIND((owner.sub_menu, submenu), bool(submenu));
        x = BIND((owner.width, row_width), (width, arrow_width),
                 (right_margin_, margin), row_width - arrow_width - margin);
        y = BIND((owner.height, row_height), (height, arrow_height),
                 (row_height - arrow_height) / 2);
    }

private:
    void on_theme_changed() override
    {
        if (owner_)
        {
            right_margin_ = owner_->resolved_theme().horizontal_padding;
        }
    }

    void draw(gfx::context ctx) override
    {
        if (!owner_)
        {
            return;
        }
        const auto ink = owner_->default_icon_color();
        SkPathBuilder path;
        path.moveTo(2, 1);
        path.lineTo(6, 5);
        path.lineTo(2, 9);
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(1.5f);
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        ctx.canvas->drawPath(path.detach(), paint);
    }

    tracking_ptr<menu_item> owner_;
    property<unit> right_margin_{light_theme().horizontal_padding};
};

menu_item::menu_item()
{
    focus_policy = circle::focus_policy::no_focus;
    icon.width = 24;
    icon.height = 24;
    update_icon_color();
    shortcut.value_changed().connect([this] {
        update_implicit_size();
        redraw();
    });
    redraw_on(highlighted);
    sub_menu.value_changed() += [this] { update_implicit_size(); };
    arrow.value_changed() += [this] { attach_arrow(); };
    arrow = retain_item(make_ptr<sub_menu_arrow>(*this));
    update_implicit_size();
}

void menu_item::attach_arrow()
{
    arrow_width_changed_.disconnect();
    arrow_destroyed_.disconnect();
    if (attached_arrow_)
    {
        detach_child(attached_arrow_);
    }
    attached_arrow_ = *arrow;
    if (attached_arrow_)
    {
        add(attached_arrow_);
        arrow_width_changed_ = attached_arrow_->width.value_changed().connect(
            [this] { update_implicit_size(); });
        arrow_destroyed_ = attached_arrow_.before_destroyed().connect(
            [this] { arrow = item_ptr{}; });
    }
    update_implicit_size();
}

unit menu_item::shortcut_width() const
{
    if (shortcut->empty())
    {
        return 0;
    }
    const auto palette = resolved_theme();
    return palette.horizontal_padding * 2 +
           detail::measure_text_width(detail::shown_shortcut(*shortcut),
                                      palette);
}

void menu_item::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto content = icon_label_implicit_size();
    // Matches draw(): check indicator, label, a gap and the shortcut.
    const unit indicator_width = palette.horizontal_padding + 12;
    const unit arrow_width =
        sub_menu.get() && *arrow ? *(*arrow)->width + palette.item_spacing : 0;
    implicit_width = std::max(
        palette.menu_width, indicator_width + palette.horizontal_padding * 2 +
                                content.width + shortcut_width() + arrow_width);
    implicit_height = std::max(palette.popup_item_height,
                               content.height + content_vertical_padding * 2);
}

color menu_item::default_icon_color() const
{
    const auto palette = resolved_theme();
    return *enabled ? palette.foreground : palette.foreground_disabled;
}

void menu_item::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = *enabled;
    if (pressed)
    {
        detail::fill_rounded_rect(ctx, 2, 1, *width - 4, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_pressed);
    }
    else if (highlighted || hovered || (active_focus && active))
    {
        detail::fill_rounded_rect(ctx, 2, 1, *width - 4, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_hovered);
    }

    const color ink = default_icon_color();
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
    const unit content_left = indicator_width + palette.horizontal_padding;
    const unit arrow_width =
        sub_menu.get() && *arrow ? *(*arrow)->width + palette.item_spacing : 0;
    draw_icon_label(
        ctx,
        {content_left, 0,
         std::max(unit{0}, *width - content_left - palette.horizontal_padding -
                               arrow_width - shortcut_width()),
         *height},
        ink, true);
    if (!shortcut->empty())
    {
        detail::draw_right_text(
            ctx, detail::shown_shortcut(*shortcut), palette.foreground_muted,
            palette, *width - palette.horizontal_padding - arrow_width, 0,
            *height);
    }
}

void menu_item::describe_accessibility(
    accessible_description& description) const
{
    abstract_button::describe_accessibility(description);
    description.role = accessible_role::menu_item;
    if (const auto child = *sub_menu)
    {
        description.states |= accessible_state::expandable;
        if (child->visible)
        {
            description.states |= accessible_state::expanded;
        }
    }
}

bool menu_item::accepts_click_key(key_code key) const
{
    return key == key_code::space || key == key_code::return_key ||
           key == key_code::return2 || key == key_code::keypad_enter;
}

} // namespace circle
