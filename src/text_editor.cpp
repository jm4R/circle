#include <circle/detail/text_editor.hpp>

#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/utils/utf8.hpp>

#include "private/apple_keys.hpp"
#include "private/text_shaping.hpp"

#include <algorithm>
#include <utility>

namespace circle::detail {
namespace {

constexpr std::size_t utf16_block_size = 4096;

int utf16_weight(char byte)
{
    const auto value = static_cast<unsigned char>(byte);
    if ((value & 0xc0) == 0x80)
    {
        return 0;
    }
    return value >= 0xf0 ? 2 : 1;
}

std::size_t byte_offset_for_codepoint(const std::string& value, int index)
{
    std::size_t offset{};
    for (int current = 0; current < std::max(0, index) && offset < value.size();
         ++current)
    {
        offset = utf8::next_codepoint(value, offset);
    }
    return offset;
}

// Like QKeySequence on Linux and Windows, cursor movement has no Alt or Meta
// variant, so Qt Quick text items leave such keys to their parents.
bool is_navigation_with_alt_or_meta(const key_event& ev)
{
    if ((ev.modifiers & (key_modifiers::alt | key_modifiers::meta)) ==
        key_modifiers::none)
    {
        return false;
    }
    switch (ev.key)
    {
    case key_code::left:
    case key_code::right:
    case key_code::up:
    case key_code::down:
    case key_code::home:
    case key_code::end:
    case key_code::page_up:
    case key_code::page_down:
        return true;
    default:
        return false;
    }
}

// Command+Backspace on macOS.
bool deletes_to_line_start(const key_event& ev)
{
    constexpr auto others =
        key_modifiers::shift | key_modifiers::alt | key_modifiers::meta;
    return apple_keyboard() && ev.key == key_code::backspace &&
           (ev.modifiers & key_modifiers::control) != key_modifiers::none &&
           (ev.modifiers & others) == key_modifiers::none;
}

// A key that types a character: no Ctrl, Alt or Meta, and not one of the
// keys SDL marks with the scancode bit.
bool produces_text(const key_event& ev)
{
    if ((ev.modifiers & (key_modifiers::control | key_modifiers::alt |
                         key_modifiers::meta)) != key_modifiers::none)
    {
        return false;
    }
    const auto code = static_cast<std::uint32_t>(ev.key);
    return code >= 0x20 && code < 0x40000000u && code != 0x7f;
}

} // namespace

text_editor::text_editor()
{
    cursor_shape = circle::cursor_shape::i_beam_cursor;

    input_method_hints.value_changed() += [this] { restart_text_input(); };
    padding.value_changed() += [this](unit value) {
        top_padding = value;
        left_padding = value;
        right_padding = value;
        bottom_padding = value;
    };
    auto relayout_all = [this] {
        invalidate_layout();
        refresh();
    };
    font.value_changed.connect(relayout_all);
    top_padding.value_changed() += relayout_all;
    left_padding.value_changed() += relayout_all;
    right_padding.value_changed() += relayout_all;
    bottom_padding.value_changed() += relayout_all;
    vertical_alignment.value_changed() += relayout_all;
    width.value_changed() += relayout_all;
    height.value_changed() += relayout_all;

    text.value_changed() += [this] { on_text_changed(); };
    auto realign = [this] {
        update_effective_alignment();
        invalidate_layout();
        refresh();
    };
    horizontal_alignment.value_changed() += realign;
    align_by_text_direction.value_changed() += realign;
    cursor_position.value_changed() += [this](int position) {
        if (syncing_state_)
        {
            return;
        }
        const auto bytes = to_bytes(position);
        set_cursor_bytes(bytes, bytes);
    };
    active_focus.value_changed() +=
        [this](bool focused) { on_focus_changed(focused); };
    read_only.value_changed() += [this] {
        cursor_visible = active_focus && !read_only;
        refresh_can_paste();
        sync_state();
        redraw();
    };
    redraw_on(color, selection_color, selected_text_color, cursor_visible);

    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus)
        {
            return;
        }
        if (auto elsewhere = detail::editing_key_elsewhere(ev);
            elsewhere && handle_key_press(*elsewhere))
        {
            ev.accepted = true;
            return;
        }
        if (deletes_to_line_start(ev) && !read_only && !has_selection())
        {
            auto select = ev;
            select.key = key_code::home;
            select.modifiers = key_modifiers::left_shift;
            handle_key_press(select);
        }
        if (!is_navigation_with_alt_or_meta(ev) && handle_key_press(ev))
        {
            ev.accepted = true;
        }
    });

    if (runtime::current())
    {
        caret_timer_ = std::make_unique<timer>();
        caret_timer_->interval = 500;
        caret_timer_->repeat = true;
        caret_timer_->triggered.connect([this] {
            show_caret_ = !show_caret_;
            redraw();
        });
    }
}

bool text_editor::is_mouse_target() const
{
    return enabled;
}

void text_editor::refresh()
{
    relayout();
    cursor_rectangle.set(caret_rectangle());
    sync_state();
    redraw();
}

void text_editor::refresh_cursor()
{
    cursor_rectangle.set(caret_rectangle());
    redraw();
}

void text_editor::on_text_changed()
{
    utf16_index_valid_ = false;
    if (!changing_text_)
    {
        auto normalized = normalize_assigned_text(utf8::sanitize(*text));
        if (normalized != *text)
        {
            text = std::move(normalized);
            return;
        }
        preedit_text.set(std::string{});
        preedit_selection_start_ = preedit_selection_length_ = 0;
        undo_stack_.clear();
        undo_separator_pending_ = false;
        redo_stack_.clear();
        cursor_ = anchor_ = cursor_after_assignment();
    }
    update_effective_alignment();
    invalidate_layout();
    refresh();
}

void text_editor::on_focus_changed(bool focused)
{
    if (auto* owner = scene())
    {
        if (focused)
        {
            owner->start_text_input(effective_input_method_hints());
        }
        else
        {
            owner->stop_text_input();
        }
    }
    cursor_visible = focused && !read_only;
    if (focused)
    {
        start_caret_blink();
        refresh_can_paste();
        redraw();
        return;
    }

    stop_caret_blink();
    selecting_with_mouse_ = false;
    clear_preedit();
    if (!persistent_selection && !selection_held_by_popup_)
    {
        anchor_ = cursor_;
    }
    on_focus_lost();
    invalidate_layout();
    refresh();
    if (finishes_editing())
    {
        editing_finished();
    }
}

circle::input_method_hints text_editor::effective_input_method_hints() const
{
    return *input_method_hints;
}

void text_editor::take_focus_from_press()
{
    if (active_focus && !read_only)
    {
        restart_text_input();
    }
    else if (takes_focus_on_press())
    {
        force_active_focus(circle::focus_reason::mouse);
    }
}

void text_editor::restart_text_input()
{
    if (!active_focus)
    {
        return;
    }
    if (auto* owner = scene())
    {
        owner->start_text_input(effective_input_method_hints());
    }
}

void text_editor::on_event(event& ev)
{
    if (!enabled)
    {
        return;
    }

    switch (ev.type)
    {
    case event_type::input_method:
        if (active_focus && !read_only)
        {
            set_preedit(ev.input_method);
            ev.input_method.accepted = true;
        }
        break;
    case event_type::text_input:
        if (active_focus && !read_only)
        {
            clear_preedit();
            if (ev.text_input.replacement_length > 0)
            {
                replace_around_cursor(ev.text_input.replacement_start,
                                      ev.text_input.replacement_length);
            }
            handle_text_input(ev.text_input.text);
            ev.text_input.accepted = true;
        }
        break;
    case event_type::pointer:
        handle_pointer_event(ev.pointer);
        break;
    default:
        break;
    }
}

void text_editor::handle_pointer_event(pointer_event& ev)
{
    const auto local = map_to_local(ev.position.x, ev.position.y);
    switch (ev.type)
    {
    case pointer_event_type::press:
    {
        if (ev.button != mouse_button::left ||
            !contains_point(ev.position.x, ev.position.y))
        {
            return;
        }
        ev.accepted = true;
        focus_on_touch_release_ = ev.device == pointer_device_type::touch;
        if (!focus_on_touch_release_)
        {
            take_focus_from_press();
        }

        const auto clicked = byte_at(local.first, local.second);
        const bool extend =
            (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
        if (!select_by_mouse)
        {
            move_cursor(clicked, false);
            return;
        }
        if (ev.click_count >= 3)
        {
            select_block_at(clicked);
            selecting_with_mouse_ = false;
            return;
        }
        drag_mode_ = ev.click_count == 2 ? select_words : *mouse_selection_mode;
        if (drag_mode_ == select_words && !extend)
        {
            drag_origin_start_ = word_start(clicked);
            drag_origin_end_ = word_end(clicked);
            if (drag_origin_start_ == drag_origin_end_ &&
                clicked < text->size())
            {
                drag_origin_end_ = utf8::next_codepoint(*text, clicked);
            }
            set_cursor_bytes(drag_origin_end_, drag_origin_start_);
        }
        else
        {
            drag_origin_start_ = drag_origin_end_ = extend ? anchor_ : clicked;
            move_cursor(clicked, extend);
        }
        selecting_with_mouse_ = true;
        break;
    }
    case pointer_event_type::move:
    {
        if (!selecting_with_mouse_ ||
            (ev.buttons & mouse_buttons::left) == mouse_buttons::none)
        {
            return;
        }
        ev.accepted = true;
        const auto target = byte_at(local.first, local.second);
        if (drag_mode_ == select_characters)
        {
            set_cursor_bytes(target, drag_origin_start_);
        }
        else if (target >= drag_origin_start_)
        {
            set_cursor_bytes(std::max(word_end(target), drag_origin_end_),
                             drag_origin_start_);
        }
        else
        {
            set_cursor_bytes(word_start(target), drag_origin_end_);
        }
        break;
    }
    case pointer_event_type::release:
    case pointer_event_type::cancel:
        if (ev.button == mouse_button::left ||
            ev.type == pointer_event_type::cancel)
        {
            selecting_with_mouse_ = false;
        }
        if (std::exchange(focus_on_touch_release_, false) &&
            ev.type == pointer_event_type::release &&
            contains_point(ev.position.x, ev.position.y))
        {
            take_focus_from_press();
        }
        break;
    }
}

// QQuickTextInput/QQuickTextEdit accept ShortcutOverride for printable text,
// caret movement and the standard editing sequences.
bool text_editor::overrides_shortcut(const key_event& pressed) const
{
    const auto ev = detail::editing_key_elsewhere(pressed).value_or(pressed);
    // A read-only editor overrides nothing, as in Qt.
    if (!active_focus || read_only)
    {
        return false;
    }
    const auto modifiers = ev.modifiers;
    const bool ctrl =
        (modifiers & key_modifiers::control) != key_modifiers::none;
    const bool alt = (modifiers & key_modifiers::alt) != key_modifiers::none;
    const bool meta = (modifiers & key_modifiers::meta) != key_modifiers::none;
    if (alt || meta)
    {
        return false;
    }
    switch (ev.key)
    {
    case key_code::left:
    case key_code::right:
    case key_code::home:
    case key_code::end:
    case key_code::backspace:
    case key_code::delete_key:
        return true;
    default:
        break;
    }
    if (!ctrl)
    {
        return produces_text(ev);
    }
    const bool shift =
        (modifiers & key_modifiers::shift) != key_modifiers::none;
    switch (ev.key)
    {
    case key_code::a:
    case key_code::c:
    case key_code::v:
    case key_code::x:
    case key_code::y:
        return !shift;
    case key_code::z:
        return true;
    default:
        return false;
    }
}

bool text_editor::handle_key_press(key_event& ev)
{
    const bool shift =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    const bool extend = shift && keyboard_selection_enabled();
    const bool ctrl =
        (ev.modifiers & key_modifiers::control) != key_modifiers::none;
    // Like QKeySequence standard keys: Ctrl+Shift+Z is Redo, but Shift, Alt
    // or Meta with Ctrl+A/C/V/X/Y is no editing command.
    const bool other_modifiers =
        (ev.modifiers & (key_modifiers::alt | key_modifiers::meta)) !=
        key_modifiers::none;
    const bool standard_ctrl = ctrl && !shift && !other_modifiers;
    const bool undo_ctrl = ctrl && !other_modifiers;
    const auto before = *text;
    const auto finish_user_edit = [&] {
        if (*text != before)
        {
            after_user_edit();
        }
    };

    switch (ev.key)
    {
    case key_code::left:
        if (ctrl)
        {
            move_cursor(previous_word(cursor_), extend);
        }
        else if (!extend && has_selection())
        {
            move_cursor(selection_low(), false);
        }
        else
        {
            move_cursor(detail::previous_grapheme(*text, cursor_), extend);
        }
        return true;

    case key_code::right:
        if (ctrl)
        {
            move_cursor(next_word(cursor_), extend);
        }
        else if (!extend && has_selection())
        {
            move_cursor(selection_high(), false);
        }
        else
        {
            move_cursor(detail::next_grapheme(*text, cursor_), extend);
        }
        return true;

    case key_code::backspace:
        if (read_only)
        {
            return true;
        }
        if (has_selection())
        {
            remove_selection();
        }
        else if (cursor_ > 0)
        {
            const auto start = ctrl ? previous_word(cursor_)
                                    : utf8::prev_codepoint(*text, cursor_);
            edit_bytes(start, cursor_, {});
        }
        finish_user_edit();
        return true;

    case key_code::delete_key:
        if (read_only)
        {
            return true;
        }
        if (has_selection())
        {
            remove_selection();
        }
        else if (cursor_ < text->size())
        {
            // Like Qt, Delete removes a grapheme cluster while Backspace
            // removes one code point, so combining sequences stay editable.
            const auto end = ctrl ? next_word(cursor_)
                                  : detail::next_grapheme(*text, cursor_);
            edit_bytes(cursor_, end, {});
        }
        finish_user_edit();
        return true;

    case key_code::a:
        if (!standard_ctrl)
        {
            break;
        }
        select_all();
        return true;

    case key_code::c:
        if (!standard_ctrl)
        {
            break;
        }
        copy();
        return true;

    case key_code::x:
        if (!standard_ctrl)
        {
            break;
        }
        cut();
        finish_user_edit();
        return true;

    case key_code::v:
        if (!standard_ctrl)
        {
            break;
        }
        read_clipboard(&text_editor::paste_user_text);
        return true;

    case key_code::z:
        if (!undo_ctrl)
        {
            break;
        }
        if (shift)
        {
            redo();
        }
        else
        {
            undo();
        }
        finish_user_edit();
        return true;

    case key_code::y:
        if (!standard_ctrl)
        {
            break;
        }
        redo();
        finish_user_edit();
        return true;

    default:
        break;
    }
    // Like QQuickTextInput/QQuickTextEdit, an editable editor consumes a
    // printable key (its text arrives as text input), so the key does not
    // reach the parents' handlers; a read-only one passes it on.
    return !read_only && produces_text(ev);
}

void text_editor::handle_text_input(const std::string& value)
{
    const auto before = *text;
    before_user_insertion();
    const auto inserted = prepare_insertion(utf8::sanitize(value),
                                            selection_high() - selection_low());
    if (!inserted.empty())
    {
        edit_bytes(selection_low(), selection_high(), inserted);
    }
    if (*text != before)
    {
        after_user_edit();
    }
}

void text_editor::insert_user_text(const std::string& value)
{
    if (read_only)
    {
        return;
    }
    const auto inserted =
        prepare_insertion(value, selection_high() - selection_low());
    if (inserted.empty())
    {
        return;
    }
    edit_bytes(selection_low(), selection_high(), inserted);
    after_user_edit();
}

void text_editor::clear()
{
    if (text->empty())
    {
        return;
    }
    clear_preedit();
    edit_bytes(0, text->size(), {});
}

void text_editor::copy()
{
    if (!reveals_text() || !has_selection())
    {
        return;
    }
    if (auto* owner = scene())
    {
        owner->set_clipboard_text(
            text->substr(selection_low(), selection_high() - selection_low()));
        refresh_can_paste();
    }
}

void text_editor::cut()
{
    if (read_only || !reveals_text() || !has_selection())
    {
        return;
    }
    copy();
    remove_selection();
}

void text_editor::paste()
{
    read_clipboard(&text_editor::paste_text);
}

void text_editor::read_clipboard(
    void (text_editor::*insert)(const std::string&))
{
    auto* owner = scene();
    if (read_only || !owner)
    {
        return;
    }
    // A browser also has a clipboard to request, but asks the user first.
    if (owner->platform_services().read_clipboard)
    {
        (this->*insert)(owner->clipboard_text());
        return;
    }
    owner->request_clipboard_text(
        [self = tracking_from(this), insert](std::string value) {
            if (self && !self->read_only)
            {
                ((*self).*insert)(value);
            }
        });
}

void text_editor::paste_user_text(const std::string& value)
{
    if (read_only || value.empty())
    {
        return;
    }
    const auto before = *text;
    before_user_insertion();
    paste_text(value);
    if (*text != before)
    {
        after_user_edit();
    }
}

void text_editor::paste_text(const std::string& value)
{
    if (read_only)
    {
        return;
    }
    const auto pasted = prepare_insertion(utf8::sanitize(value),
                                          selection_high() - selection_low());
    if (pasted.empty())
    {
        return;
    }
    edit_bytes(selection_low(), selection_high(), pasted);
}

horizontal_alignment text_editor::alignment_for(bool right_to_left) const
{
    const bool mirrored = align_by_text_direction && right_to_left &&
                          horizontal_alignment == align_left;
    return mirrored ? align_right : *horizontal_alignment;
}

void text_editor::update_effective_alignment()
{
    effective_horizontal_alignment.set(
        alignment_for(detail::is_right_to_left(*text)));
}

void text_editor::undo()
{
    if (read_only || undo_stack_.empty())
    {
        return;
    }
    auto step = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    auto updated = *text;
    updated.replace(step.start, step.inserted.size(), step.removed);
    const auto cursor = step.cursor_before;
    const auto anchor = step.anchor_before;
    redo_stack_.push_back(std::move(step));
    assign_text(std::move(updated), cursor, anchor);
}

void text_editor::redo()
{
    if (read_only || redo_stack_.empty())
    {
        return;
    }
    auto step = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    auto updated = *text;
    updated.replace(step.start, step.removed.size(), step.inserted);
    const auto cursor = step.cursor_after;
    const auto anchor = step.anchor_after;
    undo_stack_.push_back(std::move(step));
    undo_separator_pending_ = separate_undo_on_move_;
    assign_text(std::move(updated), cursor, anchor);
}

void text_editor::deselect()
{
    set_cursor_bytes(cursor_, cursor_);
}

void text_editor::select(int start, int end)
{
    if (start < 0 || end < 0 || start > *length || end > *length)
    {
        return;
    }
    set_cursor_bytes(to_bytes(end), to_bytes(start));
}

void text_editor::select_all()
{
    set_cursor_bytes(text->size(), 0);
}

void text_editor::select_word()
{
    set_cursor_bytes(word_end(cursor_), word_start(cursor_));
}

void text_editor::select_block_at(std::size_t /*byte*/)
{
    select_all();
}

std::string text_editor::get_text(int start, int end) const
{
    auto first = to_bytes(std::clamp(start, 0, *length));
    auto last = to_bytes(std::clamp(end, 0, *length));
    if (first > last)
    {
        std::swap(first, last);
    }
    return text->substr(first, last - first);
}

void text_editor::insert(int position, const std::string& value)
{
    if (position < 0 || position > *length)
    {
        return;
    }
    const auto at = to_bytes(position);
    const auto inserted = prepare_insertion(utf8::sanitize(value), 0);
    if (inserted.empty())
    {
        return;
    }

    const auto shift = inserted.size();
    const auto shifted = [&](std::size_t offset) {
        return at <= offset ? offset + shift : offset;
    };
    edit_bytes(at, at, inserted, shifted(cursor_), shifted(anchor_));
}

void text_editor::remove(int start, int end)
{
    auto first = to_bytes(std::clamp(start, 0, *length));
    auto last = to_bytes(std::clamp(end, 0, *length));
    if (first > last)
    {
        std::swap(first, last);
    }
    if (first == last)
    {
        return;
    }

    const auto shifted = [&](std::size_t offset) {
        return offset <= first ? offset
                               : offset - (std::min(offset, last) - first);
    };
    edit_bytes(first, last, {}, shifted(cursor_), shifted(anchor_));
}

void text_editor::move_cursor_selection(int position, selection_mode_t mode)
{
    const auto target = to_bytes(position);
    if (mode == select_characters)
    {
        move_cursor(target, true);
        return;
    }
    if (target >= anchor_)
    {
        set_cursor_bytes(word_end(target), word_start(anchor_));
    }
    else
    {
        set_cursor_bytes(word_start(target), word_end(anchor_));
    }
}

int text_editor::position_at(float x, float y) const
{
    return to_position(byte_at(x, y));
}

rect text_editor::position_to_rectangle(int position) const
{
    return byte_rectangle(to_bytes(position));
}

std::optional<rect> text_editor::input_method_area() const
{
    if (!active_focus)
    {
        return {};
    }
    const auto area = *cursor_rectangle;
    const auto origin = map_to_scene(area.x, area.y);
    return rect{origin.first, origin.second, area.width,
                std::max(1.0f, area.height)};
}

std::optional<input_method_state> text_editor::input_method_query() const
{
    const auto area = input_method_area();
    if (!area)
    {
        return {};
    }
    input_method_state state;
    state.enabled = !read_only;
    state.hints = effective_input_method_hints();
    state.cursor_rectangle = *area;
    if (!reveals_text())
    {
        return state;
    }
    // A bounded window keeps the query cheap for large documents.
    constexpr std::size_t window = 1024;
    const auto& value = *text;
    auto begin = selection_low() > window ? selection_low() - window : 0;
    auto end = std::min(value.size(), selection_high() + window);
    while (begin > 0 &&
           (static_cast<unsigned char>(value[begin]) & 0xc0u) == 0x80u)
    {
        --begin;
    }
    while (end < value.size() &&
           (static_cast<unsigned char>(value[end]) & 0xc0u) == 0x80u)
    {
        ++end;
    }
    state.surrounding_text = value.substr(begin, end - begin);
    state.cursor_position =
        utf8::utf16_length(state.surrounding_text, cursor_ - begin);
    state.anchor_position =
        utf8::utf16_length(state.surrounding_text, anchor_ - begin);
    return state;
}

void text_editor::replace_around_cursor(int start, int length)
{
    const int cursor = to_position(cursor_);
    const int first = std::clamp(cursor + start, 0, *this->length);
    const int last = std::clamp(first + length, first, *this->length);
    if (last > first)
    {
        edit_bytes(to_bytes(first), to_bytes(last), {});
    }
}

void text_editor::publish_implicit_size(unit content_width, unit content_height)
{
    implicit_width = content_width;
    implicit_height = content_height;
}

std::string text_editor::normalize_assigned_text(std::string value) const
{
    return value;
}

std::string text_editor::prepare_insertion(std::string value,
                                           std::size_t /*replaced_bytes*/) const
{
    return value;
}

std::size_t text_editor::cursor_after_assignment() const
{
    return text->size();
}

std::size_t text_editor::preedit_caret_bytes() const
{
    return byte_offset_for_codepoint(*preedit_text, preedit_selection_start_);
}

std::pair<std::size_t, std::size_t> text_editor::preedit_selection_bytes() const
{
    return {preedit_caret_bytes(),
            byte_offset_for_codepoint(*preedit_text,
                                      preedit_selection_start_ +
                                          preedit_selection_length_)};
}

bool text_editor::caret_painted() const
{
    return cursor_visible && !read_only && show_caret_;
}

void text_editor::assign_text(std::string value, std::size_t cursor,
                              std::size_t anchor)
{
    cursor_ = cursor;
    anchor_ = anchor;
    if (value == *text)
    {
        refresh();
        return;
    }
    changing_text_ = true;
    text = std::move(value);
    changing_text_ = false;
}

void text_editor::edit_bytes(std::size_t start, std::size_t end,
                             const std::string& value)
{
    const auto cursor = start + value.size();
    edit_bytes(start, end, value, cursor, cursor);
}

void text_editor::edit_bytes(std::size_t start, std::size_t end,
                             const std::string& value, std::size_t cursor,
                             std::size_t anchor)
{
    auto updated = *text;
    updated.replace(start, end - start, value);
    auto validated = updated;
    auto validated_cursor = cursor;
    if (!accepts_edit(start, end, value, validated, validated_cursor))
    {
        return;
    }
    if (validated != updated)
    {
        undo_separator_pending_ = false;
        undo_stack_.push_back({0, *text, validated, cursor_, anchor_,
                               validated_cursor, validated_cursor});
        redo_stack_.clear();
        assign_text(std::move(validated), validated_cursor, validated_cursor);
        return;
    }
    if (validated_cursor != cursor)
    {
        cursor = anchor = validated_cursor;
    }
    record_undo({start, text->substr(start, end - start), value, cursor_,
                 anchor_, cursor, anchor});
    redo_stack_.clear();
    assign_text(std::move(updated), cursor, anchor);
}

void text_editor::record_undo(undo_step step)
{
    // QQuickTextInput separates edits even when the caret returns to its
    // old position. QTextDocument can merge them based on adjacency alone.
    const bool separate = undo_separator_pending_;
    undo_separator_pending_ = false;
    if (!separate && !undo_stack_.empty() && redo_stack_.empty())
    {
        auto& previous = undo_stack_.back();
        const bool continues = previous.cursor_after == step.cursor_before &&
                               previous.anchor_after == step.anchor_before &&
                               step.cursor_before == step.anchor_before;
        // A line break is a step of its own, as QTextDocument starts a new
        // block for it.
        const bool typing =
            step.removed.empty() && !step.inserted.empty() &&
            !previous.inserted.empty() &&
            step.start == previous.start + previous.inserted.size() &&
            step.inserted.find('\n') == std::string::npos &&
            previous.inserted.back() != '\n';
        const bool deleting = step.inserted.empty() && !step.removed.empty() &&
                              previous.inserted.empty() &&
                              !previous.removed.empty();
        if (continues && typing)
        {
            previous.inserted += step.inserted;
            previous.cursor_after = step.cursor_after;
            previous.anchor_after = step.anchor_after;
            return;
        }
        if (continues && deleting &&
            step.start + step.removed.size() == previous.start)
        {
            previous.start = step.start;
            previous.removed.insert(0, step.removed);
            previous.cursor_after = step.cursor_after;
            previous.anchor_after = step.anchor_after;
            return;
        }
        if (continues && deleting && step.start == previous.start)
        {
            previous.removed += step.removed;
            previous.cursor_after = step.cursor_after;
            previous.anchor_after = step.anchor_after;
            return;
        }
    }
    undo_stack_.push_back(std::move(step));
}

void text_editor::set_cursor_bytes(std::size_t cursor, std::size_t anchor)
{
    if (separate_undo_on_move_ && cursor != cursor_)
    {
        undo_separator_pending_ = true;
    }
    cursor_ = std::min(cursor, text->size());
    anchor_ = std::min(anchor, text->size());
    show_caret_ = true;
    refresh();
}

void text_editor::move_cursor(std::size_t cursor, bool extend_selection)
{
    set_cursor_bytes(cursor, extend_selection ? anchor_ : cursor);
}

void text_editor::remove_selection()
{
    if (!has_selection())
    {
        return;
    }
    edit_bytes(selection_low(), selection_high(), {});
}

void text_editor::ensure_utf16_index() const
{
    if (utf16_index_valid_)
    {
        return;
    }
    const auto& value = *text;
    utf16_blocks_.clear();
    int units{};
    for (std::size_t offset{}; offset < value.size(); ++offset)
    {
        if (offset % utf16_block_size == 0)
        {
            utf16_blocks_.push_back(units);
        }
        units += utf16_weight(value[offset]);
    }
    utf16_length_ = units;
    utf16_index_valid_ = true;
}

std::size_t text_editor::to_bytes(int position) const
{
    ensure_utf16_index();
    const auto& value = *text;
    if (position <= 0 || utf16_blocks_.empty())
    {
        return 0;
    }
    const auto block = static_cast<std::size_t>(
        std::upper_bound(utf16_blocks_.begin(), utf16_blocks_.end(), position) -
        utf16_blocks_.begin() - 1);
    int units = utf16_blocks_[block];
    for (auto offset = block * utf16_block_size; offset < value.size();
         ++offset)
    {
        const int weight = utf16_weight(value[offset]);
        if (weight > 0 && units + weight > position)
        {
            return offset;
        }
        units += weight;
    }
    return value.size();
}

int text_editor::to_position(std::size_t bytes) const
{
    ensure_utf16_index();
    const auto& value = *text;
    bytes = std::min(bytes, value.size());
    if (bytes == value.size())
    {
        return utf16_length_;
    }
    const auto block = bytes / utf16_block_size;
    int units = utf16_blocks_[block];
    for (auto offset = block * utf16_block_size; offset < bytes; ++offset)
    {
        units += utf16_weight(value[offset]);
    }
    // A code point cut by the offset does not count.
    if ((static_cast<unsigned char>(value[bytes]) & 0xc0) == 0x80)
    {
        units -= utf16_weight(value[utf8::prev_codepoint(value, bytes)]);
    }
    return units;
}

std::size_t text_editor::word_start(std::size_t bytes) const
{
    const auto& value = *text;
    while (bytes > 0 && utf8::is_word_codepoint(utf8::decode_codepoint(
                            value, utf8::prev_codepoint(value, bytes))))
    {
        bytes = utf8::prev_codepoint(value, bytes);
    }
    return bytes;
}

std::size_t text_editor::word_end(std::size_t bytes) const
{
    const auto& value = *text;
    while (bytes < value.size() &&
           utf8::is_word_codepoint(utf8::decode_codepoint(value, bytes)))
    {
        bytes = utf8::next_codepoint(value, bytes);
    }
    return bytes;
}

namespace {

bool is_space_codepoint(std::uint32_t value)
{
    return value == ' ' || (value >= '\t' && value <= '\r') || value == 0xa0 ||
           (value >= 0x2000 && value <= 0x200a) || value == 0x2028 ||
           value == 0x2029 || value == 0x3000;
}

// QTextEngine::atWordSeparator: punctuation that forms its own word stop.
bool is_word_separator(std::uint32_t value)
{
    switch (value)
    {
    case '.':
    case ',':
    case '?':
    case '!':
    case '@':
    case '#':
    case '$':
    case ':':
    case ';':
    case '-':
    case '<':
    case '>':
    case '[':
    case ']':
    case '(':
    case ')':
    case '{':
    case '}':
    case '=':
    case '/':
    case '+':
    case '%':
    case '&':
    case '^':
    case '*':
    case '\'':
    case '"':
    case '`':
    case '~':
    case '|':
    case '\\':
        return true;
    default:
        return false;
    }
}

} // namespace

// Like QTextLayout::previousCursorPosition(SkipWords): skip spaces, then a
// run of separators or a run of other characters.
std::size_t text_editor::previous_word(std::size_t bytes) const
{
    if (!reveals_text())
    {
        return 0;
    }
    const auto& value = *text;
    const auto before = [&](std::size_t at) {
        return utf8::decode_codepoint(value, utf8::prev_codepoint(value, at));
    };
    // A line break is a stop of its own, as for QTextCursor's words.
    if (bytes > 0 && before(bytes) == '\n')
    {
        return bytes - 1;
    }
    while (bytes > 0 && is_space_codepoint(before(bytes)) &&
           before(bytes) != '\n')
    {
        bytes = utf8::prev_codepoint(value, bytes);
    }
    if (bytes > 0 && is_word_separator(before(bytes)))
    {
        while (bytes > 0 && is_word_separator(before(bytes)))
        {
            bytes = utf8::prev_codepoint(value, bytes);
        }
        return bytes;
    }
    while (bytes > 0 && !is_space_codepoint(before(bytes)) &&
           !is_word_separator(before(bytes)))
    {
        bytes = utf8::prev_codepoint(value, bytes);
    }
    return bytes;
}

// Like QTextLayout::nextCursorPosition(SkipWords).
std::size_t text_editor::next_word(std::size_t bytes) const
{
    if (!reveals_text())
    {
        return text->size();
    }
    const auto& value = *text;
    const auto at = [&](std::size_t offset) {
        return utf8::decode_codepoint(value, offset);
    };
    if (bytes < value.size() && at(bytes) == '\n')
    {
        return bytes + 1;
    }
    while (bytes < value.size() && is_space_codepoint(at(bytes)) &&
           at(bytes) != '\n')
    {
        bytes = utf8::next_codepoint(value, bytes);
    }
    if (bytes < value.size() && is_word_separator(at(bytes)))
    {
        while (bytes < value.size() && is_word_separator(at(bytes)))
        {
            bytes = utf8::next_codepoint(value, bytes);
        }
    }
    else
    {
        while (bytes < value.size() && !is_space_codepoint(at(bytes)) &&
               !is_word_separator(at(bytes)))
        {
            bytes = utf8::next_codepoint(value, bytes);
        }
    }
    while (bytes < value.size() && is_space_codepoint(at(bytes)) &&
           at(bytes) != '\n')
    {
        bytes = utf8::next_codepoint(value, bytes);
    }
    return bytes;
}

void text_editor::set_preedit(const input_method_event& event)
{
    const auto composition = utf8::sanitize(event.composition);
    int codepoints{};
    for (std::size_t offset{}; offset < composition.size(); ++codepoints)
    {
        offset = utf8::next_codepoint(composition, offset);
    }

    preedit_selection_start_ =
        event.selection_start < 0
            ? codepoints
            : std::clamp(event.selection_start, 0, codepoints);
    preedit_selection_length_ =
        event.selection_length < 0
            ? 0
            : std::clamp(event.selection_length, 0,
                         codepoints - preedit_selection_start_);
    preedit_text.set(composition);
    show_caret_ = true;
    invalidate_layout();
    refresh();
}

void text_editor::clear_preedit()
{
    if (preedit_text->empty() && preedit_selection_start_ == 0 &&
        preedit_selection_length_ == 0)
    {
        return;
    }
    preedit_text.set(std::string{});
    preedit_selection_start_ = 0;
    preedit_selection_length_ = 0;
    invalidate_layout();
    refresh();
}

void text_editor::sync_state()
{
    syncing_state_ = true;
    cursor_ = std::min(cursor_, text->size());
    anchor_ = std::min(anchor_, text->size());
    length.set(to_position(text->size()));
    selection_start.set(to_position(selection_low()));
    selection_end.set(to_position(selection_high()));
    selected_text.set(
        text->substr(selection_low(), selection_high() - selection_low()));
    can_undo.set(!read_only && !undo_stack_.empty());
    can_redo.set(!read_only && !redo_stack_.empty());
    input_method_composing.set(!preedit_text->empty());
    cursor_position = to_position(cursor_);
    syncing_state_ = false;
}

void text_editor::refresh_can_paste()
{
    const auto* owner = scene();
    can_paste.set(!read_only && owner && !owner->clipboard_text().empty());
}

void text_editor::start_caret_blink()
{
    show_caret_ = true;
    if (caret_timer_)
    {
        caret_timer_->restart();
    }
}

void text_editor::stop_caret_blink()
{
    if (caret_timer_)
    {
        caret_timer_->stop();
    }
    show_caret_ = true;
}

} // namespace circle::detail
