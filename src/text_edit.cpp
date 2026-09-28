#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text_edit.hpp>
#include <circle/utils/utf8.hpp>

#include "private/control_paint.hpp"
#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>

namespace circle {
namespace {

std::size_t byte_offset_for_codepoint(const std::string& text, int index)
{
    std::size_t offset{};
    for (int current = 0; current < std::max(0, index) &&
                          offset < text.size();
         ++current)
    {
        offset = utf8::next_codepoint(text, offset);
    }
    return offset;
}

} // namespace

text_edit::text_edit()
{
    cursor = "text";

    auto on_text_change = [this] {
        const auto sz = static_cast<int>(value->size());
        if (*cursor_position > static_cast<std::size_t>(sz))
            cursor_position = static_cast<std::size_t>(sz);
        select_start_ = std::clamp(select_start_, 0, sz);
        select_end_ = std::clamp(select_end_, 0, sz);
        recalculate_size();
    };

    font.value_changed.connect(on_text_change);
    value.value_changed().connect([this, on_text_change] {
        // sanitize externally-set values
        auto sanitized = utf8::sanitize(*value);
        if (sanitized.size() != value->size())
        {
            value = std::move(sanitized);
            return; // value_changed will fire again with clean string
        }
        on_text_change();
    });
    cursor_position.value_changed().connect([this](std::size_t pos) {
        if (pos > value->size())
        {
            cursor_position = value->size();
            return;
        }
        caret_dirty_ = true;
        show_caret_ = true;
        publish_input_method_area();
        redraw();
    });
    focus.value_changed().connect([this](bool focused) {
        if (auto* w = this->scene())
        {
            if (focused)
            {
                w->start_text_input();
                publish_input_method_area();
            }
            else
                w->stop_text_input();
        }
        if (focused)
            start_caret_blink();
        else
        {
            stop_caret_blink();
            clear_preedit();
        }
        redraw();
    });
    color.value_changed().connect([this] { redraw(); });
    read_only.value_changed().connect([this] { redraw(); });
    echo_mode.value_changed().connect([this] { recalculate_size(); });
    password_character.value_changed().connect([this] { recalculate_size(); });

    key_pressed.connect([this](key_event& ev) {
        if (!focus)
            return;
        if (handle_key_press(ev))
            ev.accepted = true;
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
    recalculate_size();
}

bool text_edit::is_mouse_target() const
{
    return enabled;
}

bool text_edit::has_selection() const
{
    return select_start_ != select_end_;
}

void text_edit::select_all()
{
    select_start_ = 0;
    select_end_ = static_cast<int>(value->size());
    cursor_position = static_cast<std::size_t>(select_end_);
    redraw();
}

void text_edit::select_none()
{
    select_start_ = select_end_ = static_cast<int>(*cursor_position);
    redraw();
}

void text_edit::draw(gfx::context ctx)
{
    if (!runtime::current())
        return;
    if (caret_dirty_)
        recalculate_caret();

    gfx::font_context f = runtime::current()->fonts().get(font);
    if (!ctx.canvas || !f.typeface)
        return;

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const auto layout = detail::center_text_vertically(
        metrics.fAscent, metrics.fDescent, 0, *height);
    const auto measure = [&](const std::string& text) {
        return text.empty()
                   ? 0.0f
                   : skFont.measureText(text.c_str(), text.size(),
                                        SkTextEncoding::kUTF8);
    };

    if (has_selection())
    {
        const int lo = std::min(select_start_, select_end_);
        const int hi = std::max(select_start_, select_end_);
        const float sel_left = measure_to(static_cast<std::size_t>(lo));
        const float sel_right = measure_to(static_cast<std::size_t>(hi));

        SkPaint sel_paint;
        sel_paint.setColor(SkColorSetARGB(gfx::apply_opacity(80, ctx.opacity),
                                          74, 159, 255));
        sel_paint.setAntiAlias(false);
        ctx.canvas->drawRect(
            SkRect::MakeLTRB(sel_left, layout.top, sel_right,
                             layout.top + layout.height),
            sel_paint);
    }

    const auto cursor = std::min(*cursor_position, value->size());
    const auto displayed_prefix = display_to(cursor);
    std::string displayed_composition = preedit_text_;
    if (echo_mode == password_echo)
    {
        const auto full = display_preedit();
        const auto committed = display_text();
        displayed_composition =
            full.substr(displayed_prefix.size(),
                        full.size() - committed.size());
    }
    const float preedit_left = measure(displayed_prefix);
    const auto selection_byte =
        byte_offset_for_codepoint(displayed_composition,
                                  preedit_selection_start_);
    const auto selection_end_byte =
        byte_offset_for_codepoint(
            displayed_composition,
            preedit_selection_start_ + preedit_selection_length_);
    const float preedit_selection_left =
        preedit_left + measure(displayed_composition.substr(0, selection_byte));
    const float preedit_selection_right =
        preedit_left +
        measure(displayed_composition.substr(0, selection_end_byte));
    const float draw_caret_x = preedit_text_.empty()
                                   ? static_cast<float>(caret_x_)
                                   : preedit_selection_left;

    if (!preedit_text_.empty())
    {
        SkPaint preedit_paint;
        preedit_paint.setColor(
            SkColorSetARGB(gfx::apply_opacity(180, ctx.opacity),
                           c.r, c.g, c.b));
        preedit_paint.setAntiAlias(false);
        preedit_paint.setStrokeWidth(1.0f);
        ctx.canvas->drawLine(
            preedit_left, layout.top + layout.height,
            preedit_left + measure(displayed_composition),
            layout.top + layout.height, preedit_paint);

        if (preedit_selection_length_ > 0)
        {
            SkPaint selection_paint;
            selection_paint.setColor(
                SkColorSetARGB(gfx::apply_opacity(100, ctx.opacity),
                               74, 159, 255));
            selection_paint.setAntiAlias(false);
            ctx.canvas->drawRect(
                SkRect::MakeLTRB(preedit_selection_left, layout.top,
                                 preedit_selection_right,
                                 layout.top + layout.height),
                selection_paint);
        }
    }

    const auto str = display_preedit();
    SkPaint text_paint;
    text_paint.setColor(SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity),
                                       c.r, c.g, c.b));
    text_paint.setAntiAlias(true);
    if (!str.empty())
    {
        ctx.canvas->drawSimpleText(str.c_str(), str.size(),
                                   SkTextEncoding::kUTF8, 0, layout.baseline,
                                   skFont, text_paint);
    }

    if (focus && !read_only && show_caret_)
    {
        const float top = layout.top + 2.0f;
        const float bottom = std::max(
            top + 1.0f, layout.top + std::ceil(layout.height) - 2.0f);

        SkPaint caret_paint;
        caret_paint.setColor(SkColorSetARGB(gfx::apply_opacity(200, ctx.opacity),
                                            c.r, c.g, c.b));
        caret_paint.setAntiAlias(false);
        caret_paint.setStrokeWidth(1.0f);
        ctx.canvas->drawLine(draw_caret_x, top, draw_caret_x, bottom,
                             caret_paint);
    }
}

void text_edit::on_event(event& ev)
{
    if (!enabled)
        return;

    if (ev.type == event_type::input_method)
    {
        if (focus && !read_only)
        {
            set_preedit(ev.input_method);
            ev.input_method.accepted = true;
        }
        return;
    }

    if (ev.type == event_type::text_input)
    {
        if (focus && !read_only)
        {
            clear_preedit();
            insert_text(ev.text_input.text);
            ev.text_input.accepted = true;
        }
        return;
    }

    if (ev.type != event_type::pointer ||
        ev.pointer.type != pointer_event_type::press)
        return;

    if (!contains_point(ev.pointer.position.x, ev.pointer.position.y))
        return;

    focus = true;
    ev.pointer.accepted = true;
    if (!runtime::current())
        return;

    // place cursor at click position
    const auto& text = *value;
    gfx::font_context f = runtime::current()->fonts().get(font);
    if (f.typeface && !text.empty())
    {
        const float click_x =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y).first;
        std::size_t best = 0;
        float best_dist = std::abs(click_x);
        for (std::size_t i = utf8::next_codepoint(text, 0);
             i <= text.size(); i = utf8::next_codepoint(text, i))
        {
            const float w = measure_to(i);
            const float d = std::abs(click_x - w);
            if (d < best_dist)
            {
                best = i;
                best_dist = d;
            }
            if (i == text.size())
                break;
        }
        const int pos = static_cast<int>(best);
        select_start_ = select_end_ = pos;
        cursor_position = static_cast<std::size_t>(pos);
    }
    else
    {
        const auto sz = text.size();
        cursor_position = sz;
        select_start_ = select_end_ = static_cast<int>(sz);
    }
}

bool text_edit::handle_key_press(key_event& ev)
{
    const bool shift =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    const bool ctrl =
        (ev.modifiers & key_modifiers::control) != key_modifiers::none;

    switch (ev.key)
    {
    case key_code::left:
        if (ctrl)
            move_word_left(shift);
        else if (!shift && has_selection())
        {
            const int lo = std::min(select_start_, select_end_);
            move_cursor(lo, false);
        }
        else if (*cursor_position > 0)
        {
            const auto prev = utf8::prev_codepoint(*value, *cursor_position);
            move_cursor(static_cast<int>(prev), shift);
        }
        return true;

    case key_code::right:
        if (ctrl)
            move_word_right(shift);
        else if (!shift && has_selection())
        {
            const int hi = std::max(select_start_, select_end_);
            move_cursor(hi, false);
        }
        else if (*cursor_position < value->size())
        {
            const auto next = utf8::next_codepoint(*value, *cursor_position);
            move_cursor(static_cast<int>(next), shift);
        }
        return true;

    case key_code::home:
        move_cursor(0, shift);
        return true;

    case key_code::end:
        move_cursor(static_cast<int>(value->size()), shift);
        return true;

    case key_code::backspace:
        if (read_only)
            return true;
        if (has_selection())
        {
            push_undo();
            delete_selection();
        }
        else if (*cursor_position > 0)
        {
            push_undo();
            const auto pos = *cursor_position;
            const auto prev = utf8::prev_codepoint(*value, pos);
            auto text = value.get();
            text.erase(prev, pos - prev);
            value = std::move(text);
            const int new_pos = static_cast<int>(prev);
            select_start_ = select_end_ = new_pos;
            cursor_position = static_cast<std::size_t>(new_pos);
        }
        return true;

    case key_code::delete_key:
        if (read_only)
            return true;
        if (has_selection())
        {
            push_undo();
            delete_selection();
        }
        else if (*cursor_position < value->size())
        {
            push_undo();
            const auto pos = *cursor_position;
            const auto next = utf8::next_codepoint(*value, pos);
            auto text = value.get();
            text.erase(pos, next - pos);
            value = std::move(text);
        }
        return true;

    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
        editing_finished();
        return true;

    case key_code::a:
        if (ctrl)
        {
            select_all();
            return true;
        }
        break;

    case key_code::c:
        if (ctrl)
        {
            copy();
            return true;
        }
        break;

    case key_code::x:
        if (ctrl)
        {
            cut();
            return true;
        }
        break;

    case key_code::v:
        if (ctrl)
        {
            paste();
            return true;
        }
        break;

    case key_code::z:
        if (ctrl && shift)
        {
            redo();
            return true;
        }
        if (ctrl)
        {
            undo();
            return true;
        }
        break;

    default:
        break;
    }

    return false;
}

void text_edit::insert_text(const std::string& text)
{
    if (read_only)
        return;

    const std::string safe = utf8::sanitize(text);
    if (safe.empty())
        return;

    push_undo();

    auto current = value.get();
    if (has_selection())
    {
        const int lo = std::min(select_start_, select_end_);
        const int hi = std::max(select_start_, select_end_);
        current.erase(static_cast<std::size_t>(lo),
                      static_cast<std::size_t>(hi - lo));
        current.insert(static_cast<std::size_t>(lo), safe);
        value = std::move(current);
        const int new_pos = lo + static_cast<int>(safe.size());
        select_start_ = select_end_ = new_pos;
        cursor_position = static_cast<std::size_t>(new_pos);
    }
    else
    {
        const auto pos = *cursor_position;
        current.insert(pos, safe);
        value = std::move(current);
        const int new_pos =
            static_cast<int>(pos) + static_cast<int>(safe.size());
        select_start_ = select_end_ = new_pos;
        cursor_position = static_cast<std::size_t>(new_pos);
    }
}

void text_edit::delete_selection()
{
    if (!has_selection())
        return;

    const int lo = std::min(select_start_, select_end_);
    const int hi = std::max(select_start_, select_end_);
    auto text = value.get();
    text.erase(static_cast<std::size_t>(lo),
               static_cast<std::size_t>(hi - lo));
    value = std::move(text);
    select_start_ = select_end_ = lo;
    cursor_position = static_cast<std::size_t>(lo);
}

void text_edit::cut()
{
    if (read_only || !has_selection())
        return;
    if (echo_mode == normal_echo)
        copy();
    push_undo();
    delete_selection();
}

void text_edit::copy()
{
    if (echo_mode == password_echo || !has_selection())
        return;
    const int lo = std::min(select_start_, select_end_);
    const int hi = std::max(select_start_, select_end_);
    const auto& text = *value;
    std::string sel = text.substr(static_cast<std::size_t>(lo),
                                  static_cast<std::size_t>(hi - lo));
    if (auto* owner = scene())
        owner->set_clipboard_text(sel);
}

void text_edit::paste()
{
    if (read_only)
        return;
    auto* owner = scene();
    if (!owner)
        return;
    std::string text = owner->clipboard_text();
    if (text.empty())
        return;
    // strip newlines for single-line input
    std::erase_if(text, [](char c) { return c == '\n' || c == '\r'; });
    insert_text(text);
}

void text_edit::push_undo()
{
    undo_stack_.push_back({value.get(), static_cast<int>(*cursor_position),
                           select_start_, select_end_});
    redo_stack_.clear();
}

void text_edit::undo()
{
    if (undo_stack_.empty())
        return;
    redo_stack_.push_back({value.get(), static_cast<int>(*cursor_position),
                           select_start_, select_end_});
    auto st = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    value = std::move(st.text);
    select_start_ = st.sel_start;
    select_end_ = st.sel_end;
    cursor_position = static_cast<std::size_t>(st.cursor);
}

void text_edit::redo()
{
    if (redo_stack_.empty())
        return;
    undo_stack_.push_back({value.get(), static_cast<int>(*cursor_position),
                           select_start_, select_end_});
    auto st = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    value = std::move(st.text);
    select_start_ = st.sel_start;
    select_end_ = st.sel_end;
    cursor_position = static_cast<std::size_t>(st.cursor);
}

void text_edit::move_cursor(int pos, bool extend_selection)
{
    pos = std::clamp(pos, 0, static_cast<int>(value->size()));
    if (extend_selection)
    {
        select_end_ = pos;
    }
    else
    {
        select_start_ = select_end_ = pos;
    }
    cursor_position = static_cast<std::size_t>(pos);
}

void text_edit::move_word_left(bool extend_selection)
{
    const auto& text = *value;
    std::size_t pos = *cursor_position;
    if (pos == 0)
        return;
    // step back one code point
    pos = utf8::prev_codepoint(text, pos);
    // skip non-word code points
    while (pos > 0 && !utf8::is_word_codepoint(utf8::decode_codepoint(text, pos)))
        pos = utf8::prev_codepoint(text, pos);
    // skip word code points
    while (pos > 0 &&
           utf8::is_word_codepoint(utf8::decode_codepoint(text, utf8::prev_codepoint(text, pos))))
        pos = utf8::prev_codepoint(text, pos);
    move_cursor(static_cast<int>(pos), extend_selection);
}

void text_edit::move_word_right(bool extend_selection)
{
    const auto& text = *value;
    std::size_t pos = *cursor_position;
    const auto sz = text.size();
    if (pos >= sz)
        return;
    // skip word code points
    while (pos < sz && utf8::is_word_codepoint(utf8::decode_codepoint(text, pos)))
        pos = utf8::next_codepoint(text, pos);
    // skip non-word code points
    while (pos < sz && !utf8::is_word_codepoint(utf8::decode_codepoint(text, pos)))
        pos = utf8::next_codepoint(text, pos);
    move_cursor(static_cast<int>(pos), extend_selection);
}

std::string text_edit::display_text() const
{
    return display_to(value->size());
}
void text_edit::set_preedit(const input_method_event& event)
{
    preedit_text_ = utf8::sanitize(event.composition);
    int codepoints{};
    for (std::size_t offset{}; offset < preedit_text_.size(); ++codepoints)
        offset = utf8::next_codepoint(preedit_text_, offset);

    preedit_selection_start_ =
        event.selection_start < 0
            ? codepoints
            : std::clamp(event.selection_start, 0, codepoints);
    preedit_selection_length_ =
        event.selection_length < 0
            ? 0
            : std::clamp(event.selection_length, 0,
                         codepoints - preedit_selection_start_);
    show_caret_ = true;
    recalculate_size();
}

void text_edit::clear_preedit()
{
    if (preedit_text_.empty() && preedit_selection_start_ == 0 &&
        preedit_selection_length_ == 0)
        return;
    preedit_text_.clear();
    preedit_selection_start_ = 0;
    preedit_selection_length_ = 0;
    recalculate_size();
}

std::string text_edit::display_preedit() const
{
    if (preedit_text_.empty())
        return display_text();

    std::string composition = preedit_text_;
    if (echo_mode == password_echo)
    {
        const std::string mask = password_character->empty()
                                     ? std::string{"•"}
                                     : *password_character;
        composition.clear();
        for (std::size_t offset{}; offset < preedit_text_.size();)
        {
            offset = utf8::next_codepoint(preedit_text_, offset);
            composition += mask;
        }
    }

    const auto cursor =
        std::min(*cursor_position, value->size());
    const auto prefix = display_to(cursor);
    const auto committed = display_text();
    return prefix + composition + committed.substr(prefix.size());
}

void text_edit::update_input_method_area(unit caret_x, unit text_height)
{
    const auto local_y = std::max(
        0.0f,
        (static_cast<float>(*height) - static_cast<float>(text_height)) / 2.0f);
    const auto position = map_to_scene(caret_x, local_y);
    input_method_area_ = {position.first, position.second, 1.0f,
                          std::max(1.0f, static_cast<float>(text_height))};
    if (focus)
    {
        if (auto* owner = scene())
            owner->set_text_input_area(input_method_area_);
    }
}

unit text_edit::input_method_caret_x() const
{
    if (preedit_text_.empty())
        return caret_x_;

    const auto cursor = std::min(*cursor_position, value->size());
    std::string composition = preedit_text_;
    if (echo_mode == password_echo)
    {
        const auto full = display_preedit();
        const auto committed = display_text();
        const auto prefix = display_to(cursor);
        composition = full.substr(prefix.size(),
                                  full.size() - committed.size());
    }
    const auto selection_byte = byte_offset_for_codepoint(
        composition, preedit_selection_start_);
    const auto selected_prefix = composition.substr(0, selection_byte);
    if (selected_prefix.empty() || !runtime::current())
        return static_cast<unit>(measure_to(cursor));
    const auto font_context = runtime::current()->fonts().get(font);
    if (!font_context.typeface)
        return static_cast<unit>(measure_to(cursor));
    SkFont sk_font(sk_ref_sp(font_context.typeface), font_context.size);
    return static_cast<unit>(
        measure_to(cursor) +
        sk_font.measureText(selected_prefix.c_str(), selected_prefix.size(),
                            SkTextEncoding::kUTF8));
}

void text_edit::publish_input_method_area()
{
    if (!focus)
        return;
    if (caret_dirty_)
        recalculate_caret();
    update_input_method_area(input_method_caret_x(), text_height_);
}

std::string text_edit::display_to(std::size_t source_bytes) const
{
    const auto& source = *value;
    source_bytes = std::min(source_bytes, source.size());
    if (echo_mode == normal_echo)
        return source.substr(0, source_bytes);

    const std::string mask = password_character->empty()
        ? std::string{"•"}
        : *password_character;
    std::string result;
    std::size_t pos = 0;
    while (pos < source_bytes)
    {
        const std::size_t next = utf8::next_codepoint(source, pos);
        if (next > source_bytes || next == pos)
            break;
        result += mask;
        pos = next;
    }
    return result;
}

float text_edit::measure_to(std::size_t pos) const
{
    if (!runtime::current())
        return 0.0f;
    const auto str = display_to(pos);
    if (str.empty())
        return 0.0f;
    gfx::font_context f = runtime::current()->fonts().get(font);
    if (!f.typeface)
        return 0.0f;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    return skFont.measureText(str.c_str(), str.size(),
                              SkTextEncoding::kUTF8);
}

void text_edit::recalculate_caret()
{
    caret_x_ = static_cast<unit>(
        measure_to(std::min(*cursor_position, value->size())));
    caret_dirty_ = false;
}

void text_edit::recalculate_size()
{
    if (!runtime::current())
    {
        text_width_ = text_height_ = caret_x_ = {};
        implicit_width = implicit_height = {};
        caret_dirty_ = false;
        return;
    }
    gfx::font_context f = runtime::current()->fonts().get(font);
    if (!f.typeface)
    {
        text_width_ = text_height_ = caret_x_ = {};
        implicit_width = implicit_height = {};
        caret_dirty_ = false;
        return;
    }

    const auto str = display_preedit();
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);

    const float measured = str.empty()
        ? 0.0f
        : skFont.measureText(str.c_str(), str.size(), SkTextEncoding::kUTF8);

    text_width_ = static_cast<unit>(measured);
    text_height_ = static_cast<unit>(metrics.fDescent - metrics.fAscent);
    implicit_width = text_width_;
    implicit_height = text_height_;

    caret_x_ = static_cast<unit>(measure_to(
        std::min(*cursor_position, value->size())));
    caret_dirty_ = false;
    publish_input_method_area();
    redraw();
}

void text_edit::start_caret_blink()
{
    show_caret_ = true;
    if (caret_timer_)
        caret_timer_->start();
}

void text_edit::stop_caret_blink()
{
    if (caret_timer_)
        caret_timer_->stop();
    show_caret_ = true;
}

} // namespace circle
