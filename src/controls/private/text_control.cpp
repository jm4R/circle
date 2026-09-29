#include <circle/controls/detail/text_control.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle::detail {
namespace {

template <typename T>
void follow_theme(property<T>& target, T& applied, T next)
{
    if (*target == applied)
    {
        target = next;
    }
    applied = next;
}

} // namespace

template <typename Editor>
text_control<Editor>::text_control(unit implicit_background_width,
                                   bool vertical_padding)
    : implicit_background_width_{implicit_background_width},
      vertical_padding_{vertical_padding}
{
    applied_theme_.color = *this->color;
    applied_theme_.selection_color = *this->selection_color;
    applied_theme_.selected_text_color = *this->selected_text_color;
    applied_theme_.placeholder_text_color = *placeholder_text_color;
    applied_theme_.pixel_size = *this->font.pixel_size;

    this->redraw_on(placeholder_text, placeholder_text_color, hovered_);
    this->enabled.value_changed() += [this] {
        if (!effectively_enabled())
        {
            cancel_pointer_state();
        }
        apply_theme();
    };
    this->focus.value_changed() += [this] { this->redraw(); };
    hover_enabled.value_changed() += [this](bool enabled_hover) {
        if (!enabled_hover)
        {
            hovered_ = false;
        }
    };

    apply_theme();
}

template <typename Editor>
bool text_control<Editor>::is_mouse_target() const
{
    return effectively_enabled();
}

template <typename Editor>
bool text_control<Editor>::effectively_enabled() const
{
    for (const item* current = this; current; current = current->parent.get())
    {
        if (!current->enabled)
        {
            return false;
        }
    }
    return true;
}

template <typename Editor>
rect text_control<Editor>::background_rectangle() const
{
    return {0, 0, *this->width, *this->height};
}

template <typename Editor>
circle::theme text_control<Editor>::resolved_theme() const
{
    if (const auto* owner = this->scene())
    {
        return *owner->theme;
    }
    return light_theme();
}

template <typename Editor>
void text_control<Editor>::publish_implicit_size(unit content_width,
                                                 unit content_height)
{
    Editor::publish_implicit_size(
        std::max(implicit_background_width_, content_width),
        std::max(resolved_theme().control_height, content_height));
}

template <typename Editor>
void text_control<Editor>::apply_theme()
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const unit vertical = vertical_padding_ ? palette.item_spacing : 0;
    follow_theme(this->color, applied_theme_.color,
                 active ? palette.foreground : palette.foreground_disabled);
    follow_theme(this->selection_color, applied_theme_.selection_color,
                 palette.selection);
    follow_theme(this->selected_text_color, applied_theme_.selected_text_color,
                 palette.foreground);
    follow_theme(placeholder_text_color, applied_theme_.placeholder_text_color,
                 active ? palette.foreground_muted
                        : palette.foreground_disabled);
    follow_theme(this->font.pixel_size, applied_theme_.pixel_size,
                 palette.control_font_size);
    follow_theme(this->left_padding, applied_theme_.left_padding,
                 palette.horizontal_padding);
    follow_theme(this->right_padding, applied_theme_.right_padding,
                 palette.horizontal_padding);
    follow_theme(this->top_padding, applied_theme_.top_padding, vertical);
    follow_theme(this->bottom_padding, applied_theme_.bottom_padding, vertical);
    this->refresh();
}

template <typename Editor>
void text_control<Editor>::on_theme_changed()
{
    apply_theme();
}

template <typename Editor>
void text_control<Editor>::cancel_pointer_state()
{
    hovered_ = false;
    pressed_ = false;
    this->redraw();
}

template <typename Editor>
void text_control<Editor>::on_event(event& ev)
{
    if (ev.type == event_type::pointer)
    {
        if (!effectively_enabled())
        {
            cancel_pointer_state();
            return;
        }
        const auto& pointer = ev.pointer;
        const bool inside =
            this->contains_point(pointer.position.x, pointer.position.y);
        switch (pointer.type)
        {
        case pointer_event_type::move:
            hovered_ = hover_enabled && inside;
            break;
        case pointer_event_type::press:
            if (pointer.button == mouse_button::left && inside)
            {
                hovered_ = *hover_enabled;
                pressed_ = true;
                this->redraw();
            }
            break;
        case pointer_event_type::release:
            if (pointer.button == mouse_button::left)
            {
                hovered_ = hover_enabled && inside;
                pressed_ = false;
                this->redraw();
            }
            break;
        case pointer_event_type::cancel:
            cancel_pointer_state();
            break;
        }
    }
    Editor::on_event(ev);
}

template <typename Editor>
void text_control<Editor>::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const bool editing = this->focus && active;
    const auto area = background_rectangle();
    const circle::color fill = pressed_   ? palette.surface_pressed
                               : hovered_ ? palette.surface_hovered
                                          : palette.surface;
    fill_rounded_rect(ctx, area.x, area.y, area.width, area.height,
                      palette.corner_radius, fill);
    stroke_rounded_rect(ctx, area.x, area.y, area.width, area.height,
                        palette.corner_radius,
                        editing ? 2 : palette.border_width,
                        editing ? palette.focus : palette.border);

    // Like the QML Basic style, the placeholder stays visible while focused
    // and starts where the first character would.
    if (this->text->empty() && this->preedit_text->empty() &&
        !placeholder_text->empty())
    {
        const auto first = this->position_to_rectangle(0);
        draw_left_text(ctx, *placeholder_text, *placeholder_text_color,
                       *this->font.pixel_size, first.x, first.y, first.height);
    }
    Editor::draw(ctx);
}

template class text_control<text_input>;
template class text_control<text_edit>;

} // namespace circle::detail
