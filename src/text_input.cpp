#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text_input.hpp>
#include <circle/utils/utf8.hpp>

#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace circle {
namespace {

constexpr float cursor_width = 1.0f;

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

std::string truncate_to_utf16(const std::string& value, int units)
{
    return value.substr(0,
                        utf8::byte_offset_for_utf16(value, std::max(0, units)));
}

std::optional<SkFont> make_sk_font(const circle::font& font)
{
    auto* services = runtime::current();
    if (!services)
    {
        return {};
    }
    const auto context = services->fonts().get(font);
    if (!context.typeface)
    {
        return {};
    }
    return SkFont(sk_ref_sp(context.typeface), context.size);
}

SkColor sk_color(color value, float opacity)
{
    return SkColorSetARGB(gfx::apply_opacity(value.a, opacity), value.r,
                          value.g, value.b);
}

} // namespace

text_input::text_input()
{
    cursor = "text";

    padding.value_changed() += [this](unit value) {
        top_padding = value;
        left_padding = value;
        right_padding = value;
        bottom_padding = value;
    };
    auto relayout = [this] { update_layout(); };
    font.value_changed.connect(relayout);
    top_padding.value_changed() += relayout;
    left_padding.value_changed() += relayout;
    right_padding.value_changed() += relayout;
    bottom_padding.value_changed() += relayout;
    horizontal_alignment.value_changed() += relayout;
    vertical_alignment.value_changed() += relayout;
    auto_scroll.value_changed() += relayout;
    width.value_changed() += relayout;
    height.value_changed() += relayout;

    text.value_changed() += [this] { on_text_changed(); };
    cursor_position.value_changed() += [this](int position) {
        if (syncing_state_)
        {
            return;
        }
        const auto bytes = to_bytes(position);
        set_cursor_bytes(bytes, bytes);
    };
    focus.value_changed() +=
        [this](bool focused) { on_focus_changed(focused); };
    read_only.value_changed() += [this] {
        cursor_visible = focus && !read_only;
        refresh_can_paste();
        sync_state();
        redraw();
    };
    auto redisplay = [this] {
        update_layout();
        sync_state();
    };
    echo_mode.value_changed() += redisplay;
    password_character.value_changed() += redisplay;
    maximum_length.value_changed() += [this](int maximum) {
        if (*length > maximum)
        {
            text = truncate_to_utf16(*text, maximum);
        }
    };
    redraw_on(color, selection_color, selected_text_color, cursor_visible);

    key_pressed.connect([this](key_event& ev) {
        if (focus && handle_key_press(ev))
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
    update_layout();
    sync_state();
}

bool text_input::is_mouse_target() const
{
    return enabled;
}

void text_input::on_text_changed()
{
    if (changing_text_)
    {
        update_layout();
        sync_state();
        return;
    }

    auto sanitized = truncate_to_utf16(utf8::sanitize(*text), *maximum_length);
    if (sanitized != *text)
    {
        text = std::move(sanitized);
        return;
    }
    preedit_text_ = std::string{};
    preedit_selection_start_ = preedit_selection_length_ = 0;
    clear_history();
    cursor_ = anchor_ = text->size();
    update_layout();
    sync_state();
}

void text_input::on_focus_changed(bool focused)
{
    if (auto* owner = scene())
    {
        if (focused)
        {
            owner->start_text_input();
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
    password_echo_editing_ = false;
    if (!persistent_selection)
    {
        anchor_ = cursor_;
    }
    update_layout();
    sync_state();
    editing_finished();
}

void text_input::draw(gfx::context ctx)
{
    const auto sk_font = make_sk_font(font);
    if (!ctx.canvas || !sk_font)
    {
        return;
    }

    SkFontMetrics metrics{};
    sk_font->getMetrics(&metrics);
    const float left = text_left();
    const float top = text_top();
    const float bottom = top + line_height();
    const float baseline = top - metrics.fAscent;
    const float content_left = static_cast<float>(*left_padding);
    const float content_right =
        std::max(content_left, static_cast<float>(*width - *right_padding));

    ctx.canvas->save();
    if (*auto_scroll && *content_width_ > content_right - content_left)
    {
        ctx.canvas->clipRect(SkRect::MakeLTRB(content_left, 0, content_right,
                                              static_cast<float>(*height)));
    }

    const float caret_x = left + measure_to(cursor_);
    const auto preedit = layout_preedit(caret_x);
    const auto shown = display_with_preedit();

    SkPaint text_paint;
    text_paint.setAntiAlias(true);
    text_paint.setColor(sk_color(*color, ctx.opacity));
    if (!shown.empty())
    {
        ctx.canvas->drawSimpleText(shown.c_str(), shown.size(),
                                   SkTextEncoding::kUTF8, left, baseline,
                                   *sk_font, text_paint);
    }

    if (has_selection() && preedit_text_->empty())
    {
        const float selection_left = left + measure_to(selection_low());
        const float selection_right = left + measure_to(selection_high());
        const auto selection_rect =
            SkRect::MakeLTRB(selection_left, top, selection_right, bottom);
        SkPaint selection_paint;
        selection_paint.setColor(sk_color(*selection_color, ctx.opacity));
        ctx.canvas->drawRect(selection_rect, selection_paint);

        ctx.canvas->save();
        ctx.canvas->clipRect(selection_rect);
        SkPaint selected_paint = text_paint;
        selected_paint.setColor(sk_color(*selected_text_color, ctx.opacity));
        ctx.canvas->drawSimpleText(shown.c_str(), shown.size(),
                                   SkTextEncoding::kUTF8, left, baseline,
                                   *sk_font, selected_paint);
        ctx.canvas->restore();
    }

    if (!preedit_text_->empty())
    {
        SkPaint underline_paint;
        underline_paint.setColor(sk_color(*color, ctx.opacity));
        underline_paint.setStrokeWidth(1.0f);
        ctx.canvas->drawLine(preedit.left, bottom, preedit.right, bottom,
                             underline_paint);
        if (preedit_selection_length_ > 0)
        {
            SkPaint selection_paint;
            selection_paint.setColor(sk_color(*selection_color, ctx.opacity));
            ctx.canvas->drawRect(SkRect::MakeLTRB(preedit.selection_left, top,
                                                  preedit.selection_right,
                                                  bottom),
                                 selection_paint);
        }
    }

    if (cursor_visible && !read_only && show_caret_)
    {
        const float caret_top = top + 2.0f;
        const float caret_bottom =
            std::max(caret_top + 1.0f, top + std::ceil(line_height()) - 2.0f);
        SkPaint caret_paint;
        caret_paint.setColor(sk_color(*color, ctx.opacity));
        caret_paint.setStrokeWidth(cursor_width);
        ctx.canvas->drawLine(preedit.selection_left, caret_top,
                             preedit.selection_left, caret_bottom, caret_paint);
    }
    ctx.canvas->restore();
}

void text_input::on_event(event& ev)
{
    if (!enabled)
    {
        return;
    }

    switch (ev.type)
    {
    case event_type::input_method:
        if (focus && !read_only)
        {
            set_preedit(ev.input_method);
            ev.input_method.accepted = true;
        }
        break;
    case event_type::text_input:
        if (focus && !read_only)
        {
            clear_preedit();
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

void text_input::handle_pointer_event(pointer_event& ev)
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
        if (active_focus_on_press)
        {
            focus = true;
        }

        const auto clicked = byte_at(local.first);
        const bool extend =
            (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
        if (!select_by_mouse)
        {
            move_cursor(clicked, false);
            return;
        }
        if (ev.click_count >= 3)
        {
            select_all();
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
            if (!extend)
            {
                drag_origin_start_ = drag_origin_end_ = clicked;
            }
            else
            {
                drag_origin_start_ = drag_origin_end_ = anchor_;
            }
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
        const auto target = byte_at(local.first);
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
        break;
    }
}

bool text_input::handle_key_press(key_event& ev)
{
    const bool shift =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    const bool ctrl =
        (ev.modifiers & key_modifiers::control) != key_modifiers::none;
    const auto before = *text;
    const auto finish_user_edit = [&] {
        if (*text != before)
        {
            text_edited();
        }
    };

    switch (ev.key)
    {
    case key_code::left:
        if (ctrl)
        {
            move_cursor(previous_word(cursor_), shift);
        }
        else if (!shift && has_selection())
        {
            move_cursor(selection_low(), false);
        }
        else
        {
            move_cursor(utf8::prev_codepoint(*text, cursor_), shift);
        }
        return true;

    case key_code::right:
        if (ctrl)
        {
            move_cursor(next_word(cursor_), shift);
        }
        else if (!shift && has_selection())
        {
            move_cursor(selection_high(), false);
        }
        else
        {
            move_cursor(utf8::next_codepoint(*text, cursor_), shift);
        }
        return true;

    case key_code::home:
        move_cursor(0, shift);
        return true;

    case key_code::end:
        move_cursor(text->size(), shift);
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
            push_undo();
            replace_bytes(start, cursor_, {});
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
            const auto end = ctrl ? next_word(cursor_)
                                  : utf8::next_codepoint(*text, cursor_);
            push_undo();
            replace_bytes(cursor_, end, {});
        }
        finish_user_edit();
        return true;

    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
        // Like QML, the key itself stays unaccepted and reaches the parents.
        accepted();
        editing_finished();
        return false;

    case key_code::a:
        if (!ctrl)
        {
            break;
        }
        select_all();
        return true;

    case key_code::c:
        if (!ctrl)
        {
            break;
        }
        copy();
        return true;

    case key_code::x:
        if (!ctrl)
        {
            break;
        }
        cut();
        finish_user_edit();
        return true;

    case key_code::v:
        if (!ctrl)
        {
            break;
        }
        paste();
        finish_user_edit();
        return true;

    case key_code::z:
        if (!ctrl)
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
        if (!ctrl)
        {
            break;
        }
        redo();
        finish_user_edit();
        return true;

    default:
        break;
    }
    return false;
}

void text_input::handle_text_input(const std::string& value)
{
    const auto before = *text;
    if (echo_mode == password_echo_on_edit && !password_echo_editing_)
    {
        password_echo_editing_ = true;
        if (!text->empty())
        {
            push_undo();
            replace_bytes(0, text->size(), {});
        }
    }

    const auto sanitized = utf8::sanitize(value);
    if (!sanitized.empty())
    {
        const auto inserted = limit_to_maximum_length(
            sanitized, selection_high() - selection_low());
        if (!inserted.empty())
        {
            push_undo();
            replace_bytes(selection_low(), selection_high(), inserted);
        }
    }
    update_layout();
    sync_state();
    if (*text != before)
    {
        text_edited();
    }
}

void text_input::clear()
{
    if (text->empty())
    {
        return;
    }
    clear_preedit();
    push_undo();
    replace_bytes(0, text->size(), {});
}

void text_input::copy()
{
    if (echo_mode != normal || !has_selection())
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

void text_input::cut()
{
    if (read_only || echo_mode != normal || !has_selection())
    {
        return;
    }
    copy();
    remove_selection();
}

void text_input::paste()
{
    if (read_only)
    {
        return;
    }
    auto* owner = scene();
    if (!owner)
    {
        return;
    }
    auto pasted = utf8::sanitize(owner->clipboard_text());
    pasted.erase(std::remove_if(pasted.begin(), pasted.end(),
                                [](char c) { return c == '\n' || c == '\r'; }),
                 pasted.end());
    pasted =
        limit_to_maximum_length(pasted, selection_high() - selection_low());
    if (pasted.empty())
    {
        return;
    }
    push_undo();
    replace_bytes(selection_low(), selection_high(), pasted);
}

void text_input::undo()
{
    if (read_only || undo_stack_.empty())
    {
        return;
    }
    redo_stack_.push_back({*text, cursor_, anchor_});
    auto state = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    cursor_ = state.cursor;
    anchor_ = state.anchor;
    changing_text_ = true;
    text = std::move(state.text);
    changing_text_ = false;
    update_layout();
    sync_state();
}

void text_input::redo()
{
    if (read_only || redo_stack_.empty())
    {
        return;
    }
    undo_stack_.push_back({*text, cursor_, anchor_});
    auto state = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    cursor_ = state.cursor;
    anchor_ = state.anchor;
    changing_text_ = true;
    text = std::move(state.text);
    changing_text_ = false;
    update_layout();
    sync_state();
}

void text_input::deselect()
{
    set_cursor_bytes(cursor_, cursor_);
}

void text_input::select(int start, int end)
{
    if (start < 0 || end < 0 || start > *length || end > *length)
    {
        return;
    }
    set_cursor_bytes(to_bytes(end), to_bytes(start));
}

void text_input::select_all()
{
    set_cursor_bytes(text->size(), 0);
}

void text_input::select_word()
{
    set_cursor_bytes(word_end(cursor_), word_start(cursor_));
}

std::string text_input::get_text(int start, int end) const
{
    auto first = to_bytes(std::clamp(start, 0, *length));
    auto last = to_bytes(std::clamp(end, 0, *length));
    if (first > last)
    {
        std::swap(first, last);
    }
    return text->substr(first, last - first);
}

void text_input::insert(int position, const std::string& value)
{
    if (position < 0 || position > *length)
    {
        return;
    }
    const auto at = to_bytes(position);
    const auto inserted = limit_to_maximum_length(utf8::sanitize(value), 0);
    if (inserted.empty())
    {
        return;
    }

    const auto shift = inserted.size();
    const auto shifted = [&](std::size_t offset, bool inclusive) {
        return (inclusive ? at <= offset : at < offset) ? offset + shift
                                                        : offset;
    };
    const auto cursor = shifted(cursor_, true);
    const auto anchor = has_selection() ? shifted(anchor_, false) : cursor;

    push_undo();
    auto updated = *text;
    updated.insert(at, inserted);
    cursor_ = cursor;
    anchor_ = anchor;
    changing_text_ = true;
    text = std::move(updated);
    changing_text_ = false;
}

void text_input::remove(int start, int end)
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
    push_undo();
    auto updated = *text;
    updated.erase(first, last - first);
    cursor_ = shifted(cursor_);
    anchor_ = shifted(anchor_);
    changing_text_ = true;
    text = std::move(updated);
    changing_text_ = false;
}

void text_input::move_cursor_selection(int position, selection_mode_t mode)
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

void text_input::ensure_visible(int position)
{
    const float available =
        static_cast<float>(*width - *left_padding - *right_padding);
    const float x = measure_to(to_bytes(position));
    if (x - scroll_ > available - cursor_width)
    {
        scroll_ = x - available + cursor_width;
    }
    else if (x < scroll_)
    {
        scroll_ = x;
    }
    scroll_ = std::max(0.0f, scroll_);
    cursor_rectangle_ = position_to_rectangle(to_position(cursor_));
    redraw();
}

int text_input::position_at(float x, float /*y*/) const
{
    return to_position(byte_at(x));
}

rect text_input::position_to_rectangle(int position) const
{
    return {text_left() + measure_to(to_bytes(position)), text_top(),
            cursor_width, line_height()};
}

std::optional<rect> text_input::input_method_area() const
{
    if (!focus)
    {
        return {};
    }
    const auto area = *cursor_rectangle_;
    const auto origin = map_to_scene(area.x, area.y);
    return rect{origin.first, origin.second, area.width,
                std::max(1.0f, area.height)};
}

void text_input::replace_bytes(std::size_t start, std::size_t end,
                               const std::string& value)
{
    auto updated = *text;
    updated.replace(start, end - start, value);
    cursor_ = anchor_ = start + value.size();
    changing_text_ = true;
    text = std::move(updated);
    changing_text_ = false;
    update_layout();
    sync_state();
}

void text_input::set_cursor_bytes(std::size_t cursor, std::size_t anchor)
{
    cursor_ = std::min(cursor, text->size());
    anchor_ = std::min(anchor, text->size());
    show_caret_ = true;
    update_layout();
    sync_state();
}

void text_input::move_cursor(std::size_t cursor, bool extend_selection)
{
    set_cursor_bytes(cursor, extend_selection ? anchor_ : cursor);
}

void text_input::remove_selection()
{
    if (!has_selection())
    {
        return;
    }
    push_undo();
    replace_bytes(selection_low(), selection_high(), {});
}

std::string
    text_input::limit_to_maximum_length(const std::string& value,
                                        std::size_t replaced_bytes) const
{
    const int replaced =
        utf8::utf16_length(text->substr(selection_low(), replaced_bytes));
    return truncate_to_utf16(value, *maximum_length - *length + replaced);
}

std::size_t text_input::to_bytes(int position) const
{
    return utf8::byte_offset_for_utf16(*text, position);
}

int text_input::to_position(std::size_t bytes) const
{
    return utf8::utf16_length(*text, bytes);
}

std::size_t text_input::word_start(std::size_t bytes) const
{
    const auto& value = *text;
    while (bytes > 0 && utf8::is_word_codepoint(utf8::decode_codepoint(
                            value, utf8::prev_codepoint(value, bytes))))
    {
        bytes = utf8::prev_codepoint(value, bytes);
    }
    return bytes;
}

std::size_t text_input::word_end(std::size_t bytes) const
{
    const auto& value = *text;
    while (bytes < value.size() &&
           utf8::is_word_codepoint(utf8::decode_codepoint(value, bytes)))
    {
        bytes = utf8::next_codepoint(value, bytes);
    }
    return bytes;
}

std::size_t text_input::previous_word(std::size_t bytes) const
{
    if (masks_text())
    {
        return 0;
    }
    const auto& value = *text;
    while (bytes > 0 && !utf8::is_word_codepoint(utf8::decode_codepoint(
                            value, utf8::prev_codepoint(value, bytes))))
    {
        bytes = utf8::prev_codepoint(value, bytes);
    }
    return word_start(bytes);
}

std::size_t text_input::next_word(std::size_t bytes) const
{
    if (masks_text())
    {
        return text->size();
    }
    const auto& value = *text;
    bytes = word_end(bytes);
    while (bytes < value.size() &&
           !utf8::is_word_codepoint(utf8::decode_codepoint(value, bytes)))
    {
        bytes = utf8::next_codepoint(value, bytes);
    }
    return bytes;
}

std::size_t text_input::byte_at(float local_x) const
{
    const auto& value = *text;
    const float x = local_x - text_left();
    std::size_t best = 0;
    float best_distance = std::abs(x);
    for (std::size_t offset = utf8::next_codepoint(value, 0); offset > 0;
         offset = utf8::next_codepoint(value, offset))
    {
        const float distance = std::abs(x - measure_to(offset));
        if (distance < best_distance)
        {
            best = offset;
            best_distance = distance;
        }
        if (offset >= value.size())
        {
            break;
        }
    }
    return best;
}

void text_input::push_undo()
{
    undo_stack_.push_back({*text, cursor_, anchor_});
    redo_stack_.clear();
}

void text_input::clear_history()
{
    undo_stack_.clear();
    redo_stack_.clear();
}

void text_input::set_preedit(const input_method_event& event)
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
    preedit_text_ = composition;
    show_caret_ = true;
    update_layout();
    sync_state();
}

void text_input::clear_preedit()
{
    if (preedit_text_->empty() && preedit_selection_start_ == 0 &&
        preedit_selection_length_ == 0)
    {
        return;
    }
    preedit_text_ = std::string{};
    preedit_selection_start_ = 0;
    preedit_selection_length_ = 0;
    update_layout();
    sync_state();
}

bool text_input::masks_text() const
{
    return echo_mode == password ||
           (echo_mode == password_echo_on_edit && !password_echo_editing_);
}

std::string text_input::mask_character() const
{
    // Like QML, only the first character of password_character is used.
    const auto& configured = *password_character;
    if (configured.empty())
    {
        return "•";
    }
    return configured.substr(0, utf8::next_codepoint(configured, 0));
}

std::string text_input::display_to(std::size_t source_bytes) const
{
    const auto& source = *text;
    source_bytes = std::min(source_bytes, source.size());
    if (echo_mode == no_echo)
    {
        return {};
    }
    if (!masks_text())
    {
        return source.substr(0, source_bytes);
    }

    const auto mask = mask_character();
    std::string result;
    for (std::size_t offset = 0; offset < source_bytes;)
    {
        const auto next = utf8::next_codepoint(source, offset);
        if (next > source_bytes || next == offset)
        {
            break;
        }
        result += mask;
        offset = next;
    }
    return result;
}

std::string text_input::display_with_preedit() const
{
    const auto committed = display_to(text->size());
    if (preedit_text_->empty() || echo_mode == no_echo)
    {
        return committed;
    }

    std::string composition = *preedit_text_;
    if (masks_text())
    {
        composition.clear();
        const auto mask = mask_character();
        for (std::size_t offset{}; offset < preedit_text_->size();)
        {
            offset = utf8::next_codepoint(*preedit_text_, offset);
            composition += mask;
        }
    }
    const auto prefix = display_to(cursor_);
    return prefix + composition + committed.substr(prefix.size());
}

text_input::preedit_layout text_input::layout_preedit(float left) const
{
    preedit_layout result{left, left, left, left};
    if (preedit_text_->empty())
    {
        return result;
    }
    const auto sk_font = make_sk_font(font);
    if (!sk_font)
    {
        return result;
    }

    const auto full = display_with_preedit();
    const auto prefix = display_to(cursor_);
    const auto composition = full.substr(
        prefix.size(), full.size() - display_to(text->size()).size());
    const auto width_to = [&](int codepoints) {
        const auto bytes = byte_offset_for_codepoint(composition, codepoints);
        return bytes == 0
                   ? left
                   : left + sk_font->measureText(composition.c_str(), bytes,
                                                 SkTextEncoding::kUTF8);
    };
    result.selection_left = width_to(preedit_selection_start_);
    result.selection_right =
        width_to(preedit_selection_start_ + preedit_selection_length_);
    result.right = width_to(std::numeric_limits<int>::max());
    return result;
}

float text_input::measure_display(const std::string& value) const
{
    if (value.empty())
    {
        return 0.0f;
    }
    const auto sk_font = make_sk_font(font);
    if (!sk_font)
    {
        return 0.0f;
    }
    return sk_font->measureText(value.c_str(), value.size(),
                                SkTextEncoding::kUTF8);
}

float text_input::measure_to(std::size_t source_bytes) const
{
    return measure_display(display_to(source_bytes));
}

float text_input::line_height() const
{
    const auto sk_font = make_sk_font(font);
    if (!sk_font)
    {
        return 0.0f;
    }
    SkFontMetrics metrics{};
    sk_font->getMetrics(&metrics);
    return metrics.fDescent - metrics.fAscent;
}

float text_input::text_left() const
{
    const float available =
        static_cast<float>(*width - *left_padding - *right_padding);
    const float used = static_cast<float>(*content_width_);
    float offset = -scroll_;
    if (!*auto_scroll || used <= available)
    {
        switch (*horizontal_alignment)
        {
        case align_left:
            offset = 0;
            break;
        case align_right:
            offset = available - used - cursor_width;
            break;
        case align_hcenter:
            offset = (available - used) / 2.0f;
            break;
        }
    }
    return static_cast<float>(*left_padding) + offset;
}

float text_input::text_top() const
{
    const float available =
        static_cast<float>(*height - *top_padding - *bottom_padding);
    const float used = line_height();
    switch (*vertical_alignment)
    {
    case align_bottom:
        return static_cast<float>(*top_padding) + available - used;
    case align_vcenter:
        return static_cast<float>(*top_padding) + (available - used) / 2.0f;
    case align_top:
        break;
    }
    return static_cast<float>(*top_padding);
}

void text_input::update_layout()
{
    content_width_ = static_cast<unit>(measure_display(display_with_preedit()));
    content_height_ = static_cast<unit>(line_height());
    update_implicit_size();
    update_scroll();

    const float caret_x =
        layout_preedit(text_left() + measure_to(cursor_)).selection_left;
    cursor_rectangle_ = rect{caret_x, text_top(), cursor_width, line_height()};
    redraw();
}

void text_input::update_implicit_size()
{
    implicit_width = *content_width_ + *left_padding + *right_padding;
    implicit_height = *content_height_ + *top_padding + *bottom_padding;
}

void text_input::update_scroll()
{
    const float available =
        static_cast<float>(*width - *left_padding - *right_padding);
    const float used = static_cast<float>(*content_width_);
    if (!*auto_scroll || used <= available)
    {
        scroll_ = 0;
        return;
    }
    const float caret_x = layout_preedit(measure_to(cursor_)).selection_left;
    if (caret_x - scroll_ > available - cursor_width)
    {
        scroll_ = caret_x - available + cursor_width;
    }
    else if (caret_x < scroll_)
    {
        scroll_ = caret_x;
    }
    scroll_ = std::clamp(scroll_, 0.0f, used - available + cursor_width);
}

void text_input::sync_state()
{
    syncing_state_ = true;
    cursor_ = std::min(cursor_, text->size());
    anchor_ = std::min(anchor_, text->size());
    length_ = utf8::utf16_length(*text);
    display_text_ = display_with_preedit();
    selection_start_ = to_position(selection_low());
    selection_end_ = to_position(selection_high());
    selected_text_ =
        text->substr(selection_low(), selection_high() - selection_low());
    can_undo_ = !read_only && !undo_stack_.empty();
    can_redo_ = !read_only && !redo_stack_.empty();
    input_method_composing_ = !preedit_text_->empty();
    cursor_position = to_position(cursor_);
    syncing_state_ = false;
}

void text_input::refresh_can_paste()
{
    const auto* owner = scene();
    can_paste_ = !read_only && owner && !owner->clipboard_text().empty();
}

void text_input::start_caret_blink()
{
    show_caret_ = true;
    if (caret_timer_)
    {
        caret_timer_->start();
    }
}

void text_input::stop_caret_blink()
{
    if (caret_timer_)
    {
        caret_timer_->stop();
    }
    show_caret_ = true;
}

} // namespace circle
