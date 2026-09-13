#include <circle/controls/text_field.hpp>

#include "private/control_paint.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>

namespace circle {

text_field::text_field()
{
    cursor = "text";
    editor_ = add<text_edit>();
    editor_->cursor = "text";

    text.value_changed() += [this](const std::string& updated) {
        if (!syncing_ && editor_ && editor_->value != updated)
        {
            syncing_ = true;
            editor_->value = updated;
            syncing_ = false;
        }
        redraw();
    };
    editor_->value.value_changed() += [this](const std::string& updated) {
        if (!syncing_ && text != updated)
        {
            syncing_ = true;
            text = updated;
            syncing_ = false;
        }
        redraw();
    };
    enabled.value_changed() += [this](bool updated) {
        if (editor_)
            editor_->enabled = updated;
        apply_theme();
        redraw();
    };
    read_only.value_changed() += [this](bool updated) {
        if (editor_)
            editor_->read_only = updated;
        redraw();
    };
    placeholder_text.value_changed() += [this] { redraw(); };
    editor_->editing_finished += [this] { editing_finished(); };
    editor_->focus.value_changed() += [this] { redraw(); };
    width.value_changed() += [this] { layout_editor(); };
    height.value_changed() += [this] { layout_editor(); };

    update_implicit_size();
    apply_theme();
    layout_editor();
}

void text_field::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = 180;
    implicit_height = palette.control_height;
}

void text_field::apply_theme()
{
    if (!editor_)
        return;
    const auto palette = resolved_theme();
    editor_->color = effectively_enabled() ? palette.foreground
                                            : palette.foreground_disabled;
    editor_->font.pixel_size = palette.control_font_size;
}

void text_field::layout_editor()
{
    if (!editor_)
        return;
    const auto palette = resolved_theme();
    const float padding = palette.horizontal_padding;
    editor_->x = padding;
    editor_->width = std::max(0.0f, static_cast<float>(*width) - padding * 2);
    editor_->height = *height;
}

void text_field::on_theme_changed()
{
    control::on_theme_changed();
    apply_theme();
    layout_editor();
}

void text_field::on_event(const event& ev)
{
    control::on_event(ev);
    if (ev.type == event_type::sdl &&
        ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        ev.sdl->button.button == SDL_BUTTON_LEFT && hovered && editor_)
    {
        editor_->focus = true;
    }
}

void text_field::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const bool editing = editor_ && editor_->focus;
    const color fill = pressed ? palette.surface_pressed
                       : hovered ? palette.surface_hovered
                                 : palette.surface;
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                              palette.corner_radius, fill);
    detail::stroke_rounded_rect(
        ctx, 0, 0, *width, *height, palette.corner_radius,
        editing && active ? 2 : palette.border_width,
        editing && active ? palette.focus : palette.border);

    if (text->empty() && !placeholder_text->empty() && !editing)
    {
        detail::draw_left_text(ctx, *placeholder_text,
                               active ? palette.foreground_muted
                                      : palette.foreground_disabled,
                               palette.control_font_size,
                               palette.horizontal_padding, 0, *height);
    }
}

} // namespace circle
