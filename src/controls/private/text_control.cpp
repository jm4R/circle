#include <circle/accessibility.hpp>
#include <circle/controls/detail/text_control.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"

#include <include/core/SkCanvas.h>

#include <algorithm>
#include <type_traits>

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
    this->active_focus_on_tab = true;
    this->key_pressed.connect_own([this](key_event& ev) {
        const auto others =
            key_modifiers::control | key_modifiers::alt | key_modifiers::meta;
        const bool shift_only =
            (ev.modifiers & others) == key_modifiers::none &&
            (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
        if (!this->active_focus || !(ev.key == key_code::menu ||
                                     (ev.key == key_code::f10 && shift_only)))
        {
            return;
        }
        const auto caret = *this->cursor_rectangle;
        const auto anchor = this->map_to_scene(caret.x, caret.y + caret.height);
        show_context_menu({anchor.first, anchor.second});
        ev.accepted = true;
    });
    applied_theme_.color = *this->color;
    applied_theme_.selection_color = *this->selection_color;
    applied_theme_.selected_text_color = *this->selected_text_color;
    applied_theme_.placeholder_text_color = *placeholder_text_color;
    applied_theme_.pixel_size = *this->font.pixel_size;

    this->redraw_on(placeholder_text, placeholder_text_color);
    if constexpr (std::is_same_v<Editor, text_edit>)
    {
        placeholder_text.value_changed() += [this] {
            this->invalidate_layout();
            this->refresh();
        };
    }
    this->active_focus.value_changed() += [this] { this->redraw(); };
    hover_enabled.value_changed() += [this](bool enabled_hover) {
        this->redraw();
        if (!enabled_hover)
        {
            hovered_ = false;
        }
    };

    apply_theme();
}

template <typename Editor>
void text_control<Editor>::describe_accessibility(
    accessible_description& description) const
{
    Editor::describe_accessibility(description);
    description.description = *placeholder_text;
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
    unit width = std::max(implicit_background_width_, content_width);
    if constexpr (std::is_same_v<Editor, text_edit>)
    {
        if (!placeholder_text->empty())
        {
            width =
                std::max(width, measure_text_width(*placeholder_text,
                                                   *this->font.pixel_size) +
                                    *this->left_padding + *this->right_padding);
        }
    }
    else
    {
        width = implicit_background_width_ > 0 ? implicit_background_width_
                                               : content_width;
    }
    Editor::publish_implicit_size(
        width, std::max(resolved_theme().control_height, content_height));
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
void text_control<Editor>::on_effective_enabled_changed()
{
    if (!effectively_enabled())
    {
        cancel_pointer_state();
    }
    apply_theme();
}

template <typename Editor>
bool text_control<Editor>::is_hover_target() const
{
    return hover_enabled && effectively_enabled();
}

template <typename Editor>
void text_control<Editor>::on_hover(bool inside)
{
    hovered_ = inside && hover_enabled && effectively_enabled();
}

template <typename Editor>
void text_control<Editor>::cancel_pointer_state()
{
    hovered_ = false;
    if (press_and_hold_timer_)
    {
        press_and_hold_timer_->stop();
    }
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
        auto& pointer = ev.pointer;
        if (pointer.type == pointer_event_type::cancel)
        {
            cancel_pointer_state();
        }
        else
        {
            hovered_ =
                hover_enabled &&
                this->contains_point(pointer.position.x, pointer.position.y);
        }
        if (pointer.type == pointer_event_type::press &&
            pointer.button == mouse_button::right &&
            this->contains_point(pointer.position.x, pointer.position.y))
        {
            pointer.accepted = true;
            open_context_menu(pointer.position, false);
            return;
        }
        handle_press_and_hold(pointer);
    }
    Editor::on_event(ev);
}

template <typename Editor>
void text_control<Editor>::handle_press_and_hold(const pointer_event& pointer)
{
    constexpr unsigned hold_milliseconds = 800;
    constexpr float movement_tolerance = 10;

    if (pointer.type == pointer_event_type::press &&
        pointer.device == pointer_device_type::touch &&
        this->contains_point(pointer.position.x, pointer.position.y))
    {
        auto* owner = this->scene();
        if (!owner)
        {
            return;
        }
        if (!press_and_hold_timer_)
        {
            press_and_hold_timer_ =
                std::make_unique<timer>(owner->runtime_service());
            press_and_hold_timer_->repeat = false;
            press_and_hold_timer_->interval = hold_milliseconds;
            press_and_hold_timer_->triggered.connect([this] {
                this->focus_on_touch_release_ = false;
                open_context_menu(press_and_hold_position_, true);
            });
        }
        press_and_hold_position_ = pointer.position;
        press_and_hold_timer_->restart();
        return;
    }
    if (!press_and_hold_timer_ || !press_and_hold_timer_->running)
    {
        return;
    }
    const float dx = pointer.position.x - press_and_hold_position_.x;
    const float dy = pointer.position.y - press_and_hold_position_.y;
    if (pointer.type != pointer_event_type::move ||
        dx * dx + dy * dy > movement_tolerance * movement_tolerance)
    {
        press_and_hold_timer_->stop();
    }
}

template <typename Editor>
void text_control<Editor>::open_context_menu(point scene_position,
                                             bool select_word)
{
    if (this->active_focus_on_press)
    {
        this->force_active_focus(circle::focus_reason::mouse);
    }
    const auto local = this->map_to_local(scene_position.x, scene_position.y);
    const int position = this->position_at(local.first, local.second);
    const bool inside_selection =
        *this->selection_start != *this->selection_end &&
        position >= *this->selection_start && position <= *this->selection_end;
    if (!inside_selection)
    {
        this->deselect();
        this->cursor_position = position;
        if (select_word)
        {
            this->select_word();
        }
    }

    show_context_menu(scene_position);
}

template <typename Editor>
void text_control<Editor>::show_context_menu(point scene_position)
{
    if (!context_menu_)
    {
        create_context_menu();
    }
    const bool selected = *this->selection_start != *this->selection_end;
    const bool editable = !this->read_only;
    cut_item_->enabled = selected && editable && this->reveals_text();
    copy_item_->enabled = selected && this->reveals_text();
    const auto* owner = this->scene();
    paste_item_->enabled =
        editable &&
        (this->can_paste || (owner && owner->has_asynchronous_clipboard()));
    select_all_item_->enabled = !this->text->empty();

    this->selection_held_by_popup_ = true;
    context_menu_->open_at(scene_position.x, scene_position.y);
}

template <typename Editor>
void text_control<Editor>::create_context_menu()
{
    context_menu_ = this->template add<menu>();
    context_menu_->closed.connect(
        [this] { this->selection_held_by_popup_ = false; });

    cut_item_ = context_menu_->add_item("Cut");
    cut_item_->shortcut = "Ctrl+X";
    cut_item_->triggered.connect([this] {
        const auto before = *this->text;
        this->cut();
        if (*this->text != before)
        {
            this->after_user_edit();
        }
    });

    copy_item_ = context_menu_->add_item("Copy");
    copy_item_->shortcut = "Ctrl+C";
    copy_item_->triggered.connect([this] { this->copy(); });

    paste_item_ = context_menu_->add_item("Paste");
    paste_item_->shortcut = "Ctrl+V";
    paste_item_->triggered.connect([this] {
        auto* owner = this->scene();
        if (!owner)
        {
            return;
        }
        owner->request_clipboard_text(
            [editor = this->tracking_from(this)](std::string value) mutable {
                if (editor)
                {
                    editor->paste_user_text(value);
                }
            });
    });

    select_all_item_ = context_menu_->add_item("Select All");
    select_all_item_->shortcut = "Ctrl+A";
    select_all_item_->triggered.connect([this] { this->select_all(); });
}

template <typename Editor>
void text_control<Editor>::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const bool editing = this->active_focus && active;
    const auto area = background_rectangle();
    fill_rounded_rect(ctx, area.x, area.y, area.width, area.height,
                      palette.corner_radius, palette.surface);
    stroke_rounded_rect(ctx, area.x, area.y, area.width, area.height,
                        palette.corner_radius,
                        editing ? 2 : palette.border_width,
                        editing ? palette.focus : palette.border);

    // Like the QML Basic style, the placeholder fills the padded area with
    // the control's horizontal alignment and stays visible while focused,
    // except when centered. Text wider than the area keeps its start, as
    // Qt's right elision does, and is clipped (Circle has no elision).
    if (this->text->empty() && this->preedit_text->empty() &&
        !placeholder_text->empty() &&
        !(this->active_focus &&
          *this->horizontal_alignment == Editor::align_hcenter))
    {
        const auto first = this->position_to_rectangle(0);
        const float left = area.x + *this->left_padding;
        const float available =
            area.width - *this->left_padding - *this->right_padding;
        const float spare =
            available -
            measure_text_width(*placeholder_text, *this->font.pixel_size);
        const auto alignment = *this->effective_horizontal_alignment;
        const float offset = spare <= 0                           ? 0
                             : alignment == Editor::align_right   ? spare
                             : alignment == Editor::align_hcenter ? spare / 2
                                                                  : 0;
        ctx.canvas->save();
        ctx.canvas->clipRect(
            SkRect::MakeXYWH(left, area.y, available, area.height));
        draw_left_text(ctx, *placeholder_text, *placeholder_text_color,
                       *this->font.pixel_size, left + offset, first.y,
                       first.height);
        ctx.canvas->restore();
    }
    // Like QML TextField and TextArea, the text and cursor are clipped to
    // the padded area, independently of the clip property.
    const auto content = SkRect::MakeLTRB(
        static_cast<float>(area.x + *this->left_padding),
        static_cast<float>(area.y + *this->top_padding),
        static_cast<float>(area.x + area.width - *this->right_padding + 1),
        static_cast<float>(area.y + area.height - *this->bottom_padding));
    ctx.canvas->save();
    ctx.canvas->clipRect(content);
    Editor::draw(ctx);
    ctx.canvas->restore();
}

template class text_control<text_input>;
template class text_control<text_edit>;

} // namespace circle::detail
