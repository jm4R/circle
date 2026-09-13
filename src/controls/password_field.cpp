#include <circle/controls/password_field.hpp>

#include <algorithm>

namespace circle {

password_field::password_field()
{
    reveal_button_ = add<button>();
    reveal_button_->checkable = true;
    reveal_button_->clicked.connect(
        [this] { password_visible = !*password_visible; });

    password_visible.value_changed().connect([this](bool visible) {
        reveal_button_->checked = visible;
        update_echo_mode();
    });
    reveal_button_visible.value_changed().connect([this](bool visible) {
        reveal_button_->visible = visible;
        relayout();
    });
    reveal_text.value_changed().connect([this] {
        update_echo_mode();
        relayout();
    });
    conceal_text.value_changed().connect([this] {
        update_echo_mode();
        relayout();
    });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });

    update_implicit_size();
    update_echo_mode();
    relayout();
}

void password_field::update_echo_mode()
{
    editor()->echo_mode = password_visible ? text_edit::normal_echo
                                           : text_edit::password_echo;
    reveal_button_->text = password_visible ? *conceal_text : *reveal_text;
}

void password_field::relayout()
{
    const auto palette = resolved_theme();
    const unit padding = palette.horizontal_padding;
    if (!reveal_button_visible)
    {
        editor()->width = std::max(unit{0}, *width - padding * 2);
        return;
    }

    const unit button_width =
        std::max(unit{48}, *reveal_button_->implicit_width);
    reveal_button_->x = std::max(unit{0}, *width - button_width - 2);
    reveal_button_->y = 2;
    reveal_button_->width = button_width;
    reveal_button_->height = std::max(unit{0}, *height - 4);
    editor()->width = std::max(
        unit{0}, *width - button_width - padding * 2 - palette.item_spacing);
}

void password_field::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = 220;
    implicit_height = palette.control_height;
}

void password_field::on_theme_changed()
{
    text_field::on_theme_changed();
    relayout();
}

} // namespace circle
