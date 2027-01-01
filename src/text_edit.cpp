#include <circle/accessibility.hpp>
#include <circle/text_edit.hpp>
#include <circle/utils/utf8.hpp>

#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace circle {
namespace {

constexpr float cursor_width = 1.0f;

std::string normalize_line_breaks(std::string value)
{
    std::string result;
    result.reserve(value.size());
    for (std::size_t offset = 0; offset < value.size(); ++offset)
    {
        if (value[offset] != '\r')
        {
            result += value[offset];
            continue;
        }
        result += '\n';
        if (offset + 1 < value.size() && value[offset + 1] == '\n')
        {
            ++offset;
        }
    }
    return result;
}

detail::text_wrap to_text_wrap(text_edit::wrap_mode_t mode)
{
    switch (mode)
    {
    case text_edit::word_wrap:
        return detail::text_wrap::word;
    case text_edit::wrap_anywhere:
        return detail::text_wrap::anywhere;
    case text_edit::wrap:
        return detail::text_wrap::word_or_anywhere;
    case text_edit::no_wrap:
        break;
    }
    return detail::text_wrap::none;
}

} // namespace

struct text_edit::layout_state
{
    // Lays out the text with the input-method preedit inserted at the
    // cursor; text_layout keeps it as the display text.
    detail::text_layout layout;
    std::size_t display_cursor{};
    float line_height{};
    float ascent{};
    bool valid{};
    bool dirty{true};
    bool in_progress{};
};

text_edit::text_edit() : layout_{std::make_unique<layout_state>()}
{
    auto relayout_all = [this] {
        invalidate_layout();
        refresh();
    };
    wrap_mode.value_changed() += relayout_all;
    tab_stop_distance.value_changed() += relayout_all;
    // As in QQuickTextEdit, select_by_keyboard follows !read_only until it is
    // set explicitly.
    read_only.value_changed() += [this] {
        if (!explicit_select_by_keyboard_)
        {
            deriving_select_by_keyboard_ = true;
            select_by_keyboard = !*read_only;
            deriving_select_by_keyboard_ = false;
        }
    };
    select_by_keyboard.value_changed() += [this] {
        explicit_select_by_keyboard_ |= !deriving_select_by_keyboard_;
    };
    const auto follow_baseline = [this] { update_baseline(); };
    height.value_changed() += follow_baseline;
    top_padding.value_changed() += follow_baseline;
    bottom_padding.value_changed() += follow_baseline;
    vertical_alignment.value_changed() += follow_baseline;
    refresh();
}

text_edit::~text_edit() = default;

circle::input_method_hints text_edit::effective_input_method_hints() const
{
    return *input_method_hints | circle::input_method_hints::multi_line;
}

void text_edit::append(const std::string& value)
{
    insert(*length, text->empty() ? value : "\n" + value);
}

void text_edit::invalidate_layout()
{
    if (layout_)
    {
        layout_->dirty = true;
    }
}

void text_edit::relayout()
{
    if (!layout_)
    {
        return;
    }
    auto& state = *layout_;
    if (!preedit_text->empty() && state.display_cursor != cursor_byte())
    {
        state.dirty = true;
    }
    if (state.in_progress)
    {
        return;
    }
    state.in_progress = true;
    // Publishing the implicit size can resize the item and invalidate the
    // layout again from inside this call; repeat until it is stable.
    while (state.dirty)
    {
        state.dirty = false;
        state.display_cursor = cursor_byte();

        const auto sk_font = detail::make_sk_font(font);
        state.valid = static_cast<bool>(sk_font);
        if (!sk_font)
        {
            line_count.set(1 + static_cast<int>(std::count(text->begin(),
                                                           text->end(), '\n')));
            set_content_width(0);
            set_content_height(0);
            publish_implicit_size(*left_padding + *right_padding,
                                  *top_padding + *bottom_padding);
            continue;
        }

        SkFontMetrics metrics{};
        sk_font->getMetrics(&metrics);
        state.line_height = detail::line_height_of(metrics);
        state.ascent = -metrics.fAscent;
        // As in QQuickTextEdit, a negative text width (the item narrower
        // than its padding) lays the text out unwrapped; zero still wraps.
        const float text_width =
            static_cast<float>(*width - *left_padding - *right_padding);
        const float wrap_width = wrap_mode == no_wrap || text_width < 0
                                     ? std::numeric_limits<float>::infinity()
                                     : text_width;
        auto display = *text;
        display.insert(state.display_cursor, *preedit_text);
        state.layout.update(std::move(display), *sk_font,
                            to_text_wrap(*wrap_mode), wrap_width,
                            static_cast<float>(*tab_stop_distance));

        const auto lines = state.layout.line_count();
        line_count.set(static_cast<int>(lines));
        set_content_width(static_cast<unit>(state.layout.content_width()));
        set_content_height(static_cast<unit>(lines * state.line_height));
        publish_implicit_size(static_cast<unit>(state.layout.natural_width()) +
                                  *left_padding + *right_padding,
                              *content_height + *top_padding + *bottom_padding);
    }
    state.in_progress = false;
    update_baseline();
}

void text_edit::draw(gfx::context ctx)
{
    const auto sk_font = detail::make_sk_font(font);
    if (!ctx.canvas || !sk_font || !layout_->valid)
    {
        return;
    }
    const auto& state = *layout_;
    const auto& layout = state.layout;
    const auto& display = layout.text();
    const auto line_count = layout.line_count();
    const float row_height = line_height();

    SkPaint text_paint;
    text_paint.setAntiAlias(true);
    text_paint.setColor(detail::sk_color(*color, ctx.opacity));
    SkPaint selected_paint = text_paint;
    selected_paint.setColor(
        detail::sk_color(*selected_text_color, ctx.opacity));
    SkPaint selection_paint;
    selection_paint.setColor(detail::sk_color(*selection_color, ctx.opacity));

    const auto draw_runs = [&](std::size_t line, const SkPaint& paint) {
        const float left = line_left(line);
        const float baseline = line_top(line) + state.ascent;
        layout.for_each_run(line, [&](const SkTextBlob& blob, float x) {
            ctx.canvas->drawTextBlob(&blob, left + x, baseline, paint);
        });
    };
    // Horizontal extent of the display range [first, last) on a line, if the
    // range touches it. A selected line break adds a narrow block.
    const auto span_on_line =
        [&](std::size_t line, std::size_t first,
            std::size_t last) -> std::optional<std::pair<float, float>> {
        const auto value = layout.line(line);
        if (first > value.end || last < value.start)
        {
            return {};
        }
        const auto start = std::max(first, value.start);
        const auto end = std::min(last, value.end);
        const bool line_break_selected =
            last > value.end && !value.wrapped && line + 1 < line_count;
        if (start == end && !line_break_selected)
        {
            return {};
        }
        const float left = line_left(line);
        float right =
            value.wrapped && end == value.end ? value.width : layout.x_at(end);
        if (line_break_selected)
        {
            right += row_height / 4.0f;
        }
        return std::pair{left + layout.x_at(start), left + right};
    };

    const bool selecting = has_selection() && preedit_text->empty();
    const auto preedit_start = cursor_byte();
    const auto preedit_end = preedit_start + preedit_text->size();
    const auto preedit_selection = preedit_selection_bytes();
    // Only the lines inside the clip are painted, so long text costs
    // nothing for the rows scrolled out of view.
    const auto clip = ctx.canvas->getLocalClipBounds();
    const auto row_at = [&](float y) {
        return static_cast<std::size_t>(std::clamp(
            static_cast<long long>(std::floor((y - line_top(0)) / row_height)),
            0LL, static_cast<long long>(line_count) - 1));
    };
    const auto last_visible = row_at(clip.bottom());
    for (auto line = row_at(clip.top()); line <= last_visible; ++line)
    {
        const float top = line_top(line);
        draw_runs(line, text_paint);

        if (selecting)
        {
            if (const auto span =
                    span_on_line(line, selection_low(), selection_high()))
            {
                const auto area = SkRect::MakeLTRB(
                    span->first, top, span->second, top + row_height);
                ctx.canvas->drawRect(area, selection_paint);
                ctx.canvas->save();
                ctx.canvas->clipRect(area);
                draw_runs(line, selected_paint);
                ctx.canvas->restore();
            }
        }

        if (!preedit_text->empty())
        {
            if (const auto span =
                    span_on_line(line, preedit_start, preedit_end))
            {
                const float underline = top + row_height - 1.0f;
                ctx.canvas->drawLine(span->first, underline, span->second,
                                     underline, text_paint);
            }
            if (const auto span =
                    span_on_line(line, preedit_start + preedit_selection.first,
                                 preedit_start + preedit_selection.second))
            {
                ctx.canvas->drawRect(SkRect::MakeLTRB(span->first, top,
                                                      span->second,
                                                      top + row_height),
                                     selection_paint);
            }
        }
    }

    if (caret_painted())
    {
        const auto caret = caret_rectangle();
        SkPaint caret_paint;
        caret_paint.setColor(detail::sk_color(*color, ctx.opacity));
        caret_paint.setStrokeWidth(cursor_width);
        ctx.canvas->drawLine(caret.x, caret.y + 1.0f, caret.x,
                             caret.y + std::max(1.0f, caret.height - 1.0f),
                             caret_paint);
    }
}

rect text_edit::caret_rectangle() const
{
    const auto display = preedit_text->empty()
                             ? cursor_byte()
                             : cursor_byte() + preedit_caret_bytes();
    return display_rectangle(display);
}

rect text_edit::byte_rectangle(std::size_t byte) const
{
    return display_rectangle(display_offset(byte));
}

std::size_t text_edit::byte_at(float x, float y) const
{
    if (!layout_->valid)
    {
        return 0;
    }
    const auto& layout = layout_->layout;
    const auto last_line = static_cast<int>(layout.line_count()) - 1;
    const auto line = static_cast<std::size_t>(std::clamp(
        static_cast<int>(std::floor((y - line_top(0)) / line_height())), 0,
        last_line));
    return source_offset(layout.byte_at(line, x - line_left(line)));
}

std::string text_edit::normalize_assigned_text(std::string value) const
{
    return normalize_line_breaks(std::move(value));
}

std::string text_edit::prepare_insertion(std::string value,
                                         std::size_t /*replaced_bytes*/) const
{
    return normalize_line_breaks(std::move(value));
}

std::size_t text_edit::cursor_after_assignment() const
{
    return 0;
}

bool text_edit::keyboard_selection_enabled() const
{
    return select_by_keyboard;
}

void text_edit::select_block_at(std::size_t byte)
{
    const auto& value = *text;
    const auto previous_break =
        byte == 0 ? std::string::npos : value.rfind('\n', byte - 1);
    const auto start =
        previous_break == std::string::npos ? 0 : previous_break + 1;
    const auto end = std::min(value.find('\n', byte), value.size());
    set_cursor_bytes(end, start);
}

bool text_edit::handle_key_press(key_event& ev)
{
    const bool ctrl =
        (ev.modifiers & key_modifiers::control) != key_modifiers::none;
    const bool extend =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none &&
        keyboard_selection_enabled();
    const auto page_lines = [&] {
        return std::max(1, static_cast<int>(visible_height() / line_height()));
    };

    switch (ev.key)
    {
    case key_code::left:
    case key_code::right:
    case key_code::up:
    case key_code::down:
    case key_code::page_up:
    case key_code::page_down:
    case key_code::home:
    case key_code::end:
        // Like QQuickTextEdit without TextSelectableByKeyboard, the caret
        // stays put and the key goes on to the parent.
        if (!keyboard_selection_enabled())
        {
            return false;
        }
        break;
    default:
        break;
    }

    // Like QQuickTextControl's ignoreUnusedNavigationEvents, arrows that
    // move neither the cursor nor the anchor go on to the parent.
    const auto selection_state = [this] {
        return std::make_tuple(cursor_byte(), selection_low(),
                               selection_high());
    };
    const auto state_before = selection_state();

    switch (ev.key)
    {
    case key_code::left:
    case key_code::right:
        text_editor::handle_key_press(ev);
        return selection_state() != state_before;

    case key_code::up:
        move_vertically(-1, extend);
        return selection_state() != state_before;

    case key_code::down:
        move_vertically(1, extend);
        // Shift+Down on the last line selects to the end, as
        // QTextCursor::End does for QKeySequence::SelectNextLine.
        if (extend && selection_state() == state_before)
        {
            move_cursor(text->size(), true);
        }
        return selection_state() != state_before;

    case key_code::page_up:
        move_vertically(-page_lines(), extend);
        return true;

    case key_code::page_down:
        move_vertically(page_lines(), extend);
        return true;

    case key_code::home:
    case key_code::end:
    {
        if (ctrl || !layout_->valid)
        {
            move_cursor(ev.key == key_code::home ? 0 : text->size(), extend);
            return true;
        }
        const auto& layout = layout_->layout;
        const auto line =
            layout.line(layout.line_at(display_offset(cursor_byte())));
        auto target = ev.key == key_code::home ? line.start : line.end;
        if (ev.key == key_code::end && line.wrapped && target > line.start)
        {
            target = utf8::prev_codepoint(layout.text(), target);
        }
        move_cursor(source_offset(target), extend);
        return true;
    }

    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
        if (read_only ||
            (ev.modifiers & (key_modifiers::control | key_modifiers::alt |
                             key_modifiers::meta)) != key_modifiers::none)
        {
            return false;
        }
        insert_user_text("\n");
        return true;

    case key_code::tab:
        if (read_only || ctrl ||
            (ev.modifiers & key_modifiers::shift) != key_modifiers::none)
        {
            return false;
        }
        insert_user_text("\t");
        return true;

    default:
        return text_editor::handle_key_press(ev);
    }
}

float text_edit::visible_height() const
{
    return static_cast<float>(*height - *top_padding - *bottom_padding);
}

void text_edit::move_vertically(int lines, bool extend_selection)
{
    if (!layout_->valid)
    {
        return;
    }
    const auto& layout = layout_->layout;
    const auto display = display_offset(cursor_byte());
    const auto line = layout.line_at(display);
    const float x = has_preferred_x_ && preferred_x_cursor_ == cursor_byte()
                        ? preferred_x_
                        : line_left(line) + layout.x_at(display);

    // Like QQuickTextEdit, moving past the first or last line clamps to that
    // line instead of jumping to the document start or end.
    const auto last_line = static_cast<long long>(layout.line_count()) - 1;
    const auto target_line =
        std::clamp(static_cast<long long>(line) + lines, 0LL, last_line);
    if (target_line == static_cast<long long>(line))
    {
        return;
    }
    const auto row = static_cast<std::size_t>(target_line);
    const auto target = source_offset(layout.byte_at(row, x - line_left(row)));
    move_cursor(target, extend_selection);
    preferred_x_ = x;
    preferred_x_cursor_ = cursor_byte();
    has_preferred_x_ = true;
}

std::size_t text_edit::display_offset(std::size_t byte) const
{
    if (preedit_text->empty() || byte < cursor_byte())
    {
        return byte;
    }
    return byte + preedit_text->size();
}

std::size_t text_edit::source_offset(std::size_t display) const
{
    const auto cursor = cursor_byte();
    const auto composed = preedit_text->size();
    if (display <= cursor)
    {
        return display;
    }
    if (display < cursor + composed)
    {
        return cursor;
    }
    return display - composed;
}

rect text_edit::display_rectangle(std::size_t display) const
{
    if (!layout_->valid)
    {
        return {static_cast<float>(*left_padding),
                static_cast<float>(*top_padding), cursor_width, 0};
    }
    const auto& layout = layout_->layout;
    const auto line = layout.line_at(display);
    return {line_left(line) + layout.x_at(display), line_top(line),
            cursor_width, line_height()};
}

float text_edit::line_left(std::size_t line) const
{
    const float available =
        static_cast<float>(*width - *left_padding - *right_padding);
    const auto& layout = layout_->layout;
    const auto value = layout.line(line);
    const float used = value.width;
    float offset = 0;
    // Like QQuickTextEdit, every paragraph follows the alignment chosen for
    // the whole text, whatever its own direction.
    switch (*effective_horizontal_alignment)
    {
    case align_right:
        offset = available - used - cursor_width;
        break;
    case align_hcenter:
        offset = (available - used) / 2.0f;
        break;
    case align_left:
        break;
    }
    return static_cast<float>(*left_padding) + offset;
}

float text_edit::line_top(std::size_t line) const
{
    const float available =
        static_cast<float>(*height - *top_padding - *bottom_padding);
    const float used = static_cast<float>(*content_height);
    float offset = 0;
    switch (*vertical_alignment)
    {
    case align_bottom:
        offset = available - used;
        break;
    case align_vcenter:
        offset = (available - used) / 2.0f;
        break;
    case align_top:
        break;
    }
    return static_cast<float>(*top_padding) + offset +
           static_cast<float>(line) * line_height();
}

void text_edit::update_baseline()
{
    if (!layout_->in_progress)
    {
        baseline_offset = line_top(0) + layout_->ascent;
    }
}

float text_edit::line_height() const
{
    return layout_->line_height;
}

void text_edit::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::editable_text;
    description.value = *text;
    description.states |= accessible_state::multi_line;
    description.states |=
        read_only ? accessible_state::read_only : accessible_state::editable;
    description.actions |= accessible_action::set_focus;
}

} // namespace circle
