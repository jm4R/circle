#include <circle/dialog.hpp>

#include <circle/window.hpp>

#include "private/control_paint.hpp"

#include <SDL3/SDL_keycode.h>

#include <algorithm>

namespace circle {

dialog::dialog()
    : content_item{make_ptr<item>()},
      accept_button_owner_{make_ptr<button>()},
      reject_button_owner_{make_ptr<button>()}
{
    modal = true;
    close_on_press_outside = false;
    close_on_escape = false;
    update_implicit_size();

    accept_button_ = accept_button_owner_;
    reject_button_ = reject_button_owner_;
    add(item::tracking_from(content_item.get()));
    add(item::tracking_from(accept_button_.get()));
    add(item::tracking_from(reject_button_.get()));

    accept_button_->text = *accept_text;
    reject_button_->text = *reject_text;
    accept_button_->clicked.connect([this] { accept(); });
    reject_button_->clicked.connect([this] { reject(); });

    accept_text.value_changed().connect([this](const std::string& value) {
        accept_button_->text = value;
        relayout();
    });
    reject_text.value_changed().connect([this](const std::string& value) {
        reject_button_->text = value;
        relayout();
    });
    accept_button_visible.value_changed().connect([this](bool value) {
        accept_button_->visible = value;
        relayout();
    });
    reject_button_visible.value_changed().connect([this](bool value) {
        reject_button_->visible = value;
        relayout();
    });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });
    title.value_changed().connect([this] { redraw(); });
    shown.connect([this] {
        result = no_result;
        if (accept_button_visible)
            accept_button_->focus = true;
        else if (reject_button_visible)
            reject_button_->focus = true;
    });
    key_pressed.connect([this](key_event& ev) {
        if (opened && ev.key == SDLK_ESCAPE)
        {
            reject();
            ev.accepted = true;
        }
    });

    relayout();
}

void dialog::open()
{
    result = no_result;
    popup::open();
}

void dialog::open_centered()
{
    if (auto* owner = window())
    {
        x = std::max(unit{0}, (*owner->width - *width) / 2);
        y = std::max(unit{0}, (*owner->height - *height) / 2);
    }
    open();
}

void dialog::accept()
{
    done(accepted_result);
}

void dialog::reject()
{
    done(rejected_result);
}

void dialog::done(result_t value)
{
    if (!opened)
        return;
    result = value;
    popup::close();
    if (value == accepted_result)
        accepted();
    else if (value == rejected_result)
        rejected();
    finished(value);
}

void dialog::draw(gfx::context ctx)
{
    popup::draw(ctx);
    const auto palette = resolved_theme();
    detail::draw_left_text(ctx, *title, palette.foreground,
                           palette.control_font_size + 2,
                           palette.horizontal_padding, 0,
                           palette.control_height + palette.item_spacing);
}

void dialog::update_implicit_size()
{
    implicit_width = 360;
    implicit_height = 220;
}

void dialog::on_theme_changed()
{
    popup::on_theme_changed();
    relayout();
}

void dialog::relayout()
{
    const auto palette = resolved_theme();
    const unit padding = palette.horizontal_padding;
    const unit header_height = palette.control_height + palette.item_spacing;
    const unit footer_height = palette.control_height + palette.item_spacing * 2;

    content_item->x = padding;
    content_item->y = header_height;
    content_item->width = std::max(unit{0}, *width - padding * 2);
    content_item->height =
        std::max(unit{0}, *height - header_height - footer_height);
    content_item->clip = true;

    unit right = *width - padding;
    if (accept_button_visible)
    {
        accept_button_->width = std::max(unit{72}, *accept_button_->implicit_width);
        accept_button_->height = palette.control_height;
        accept_button_->x = right - *accept_button_->width;
        accept_button_->y = *height - padding - *accept_button_->height;
        right = *accept_button_->x - palette.item_spacing;
    }
    if (reject_button_visible)
    {
        reject_button_->width = std::max(unit{72}, *reject_button_->implicit_width);
        reject_button_->height = palette.control_height;
        reject_button_->x = right - *reject_button_->width;
        reject_button_->y = *height - padding - *reject_button_->height;
    }
}

} // namespace circle
