#include <circle/accessibility.hpp>
#include <circle/text_input.hpp>
#include <circle/utils/utf8.hpp>

#include "private/input_mask.hpp"
#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace circle {
namespace {

constexpr float cursor_width = 1.0f;

std::string truncate_to_utf16(const std::string& value, int units)
{
    return value.substr(0,
                        utf8::byte_offset_for_utf16(value, std::max(0, units)));
}

} // namespace

struct text_input::shaped_display
{
    std::string text;
    std::vector<std::size_t> offsets;
    detail::shaped_line line;
};

text_input::text_input()
{
    separate_undo_on_move_ = true;
    auto redisplay = [this] {
        invalidate_layout();
        refresh();
    };
    echo_mode.value_changed() += redisplay;
    echo_mode.value_changed() += [this] { restart_text_input(); };
    password_character.value_changed() += redisplay;
    auto_scroll.value_changed() += redisplay;
    maximum_length.value_changed() += [this](int maximum) {
        if (*length > maximum)
        {
            text = truncate_to_utf16(*text, maximum);
        }
    };
    text.value_changed() += [this] { update_acceptable_input(); };
    input_mask.value_changed() += [this](const std::string& mask) {
        auto parsed = detail::input_mask::parse(mask);
        mask_ = parsed
                    ? std::make_unique<detail::input_mask>(std::move(*parsed))
                    : nullptr;
        const auto formatted = normalize_assigned_text(*text);
        if (formatted != *text)
        {
            text = formatted;
        }
        update_acceptable_input();
    };
    validator.value_changed() +=
        [this](const tracking_ptr<circle::validator>& assigned) {
            validator_changed_.disconnect();
            if (auto observed = assigned)
            {
                validator_changed_ = observed->changed.connect(
                    [this] { update_acceptable_input(); });
            }
            update_acceptable_input();
        };
    const auto follow_baseline = [this] { update_baseline(); };
    height.value_changed() += follow_baseline;
    top_padding.value_changed() += follow_baseline;
    bottom_padding.value_changed() += follow_baseline;
    vertical_alignment.value_changed() += follow_baseline;
    refresh();
}

text_input::~text_input() = default;

validator::state_t text_input::validation_state(std::string& candidate,
                                                int& position) const
{
    auto observed = *validator;
    if (!observed)
    {
        return validator::acceptable;
    }
    return observed->validate(candidate, position);
}

void text_input::update_acceptable_input()
{
    auto candidate = mask_ ? mask_->strip(*text) : *text;
    int position = utf8::utf16_length(candidate);
    acceptable_input.set((!mask_ || mask_->is_acceptable(*text)) &&
                         validation_state(candidate, position) ==
                             validator::acceptable);
}

bool text_input::accepts_edit(std::size_t start, std::size_t end,
                              const std::string& inserted,
                              std::string& candidate, std::size_t& cursor) const
{
    if (mask_)
    {
        const auto& current = *text;
        const auto to_code_points = [&current](std::size_t bytes) {
            std::size_t count = 0;
            for (std::size_t offset = 0;
                 offset < bytes && offset < current.size();
                 offset = utf8::next_codepoint(current, offset))
            {
                ++count;
            }
            return count;
        };
        const bool backward =
            inserted.empty() && end == cursor_byte() && start < end;
        auto edited = mask_->edit(current, to_code_points(start),
                                  to_code_points(end), inserted, backward);
        if (!edited)
        {
            return false;
        }
        candidate = std::move(edited->first);
        cursor = 0;
        for (std::size_t i = 0; i < edited->second && cursor < candidate.size();
             ++i)
        {
            cursor = utf8::next_codepoint(candidate, cursor);
        }
    }
    if (!*validator)
    {
        return true;
    }
    if (mask_)
    {
        auto stripped = mask_->strip(candidate);
        int position = utf8::utf16_length(stripped);
        return validation_state(stripped, position) != validator::invalid;
    }
    int position = utf8::utf16_length(candidate, cursor);
    const auto original = candidate;
    if (validation_state(candidate, position) == validator::invalid)
    {
        return false;
    }
    if (candidate != original)
    {
        cursor = utf8::byte_offset_for_utf16(candidate, position);
    }
    return true;
}

bool text_input::make_acceptable()
{
    if (acceptable_input)
    {
        return true;
    }
    if (auto observed = *validator; observed && !mask_)
    {
        auto fixed = *text;
        observed->fixup(fixed);
        int position = utf8::utf16_length(fixed);
        if (fixed != *text &&
            validation_state(fixed, position) == validator::acceptable)
        {
            text = std::move(fixed);
        }
    }
    return acceptable_input;
}

bool text_input::finishes_editing()
{
    return make_acceptable();
}

void text_input::draw(gfx::context ctx)
{
    const auto sk_font = detail::make_sk_font(font);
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
    if (*auto_scroll && *content_width > content_right - content_left)
    {
        ctx.canvas->clipRect(SkRect::MakeLTRB(content_left, 0, content_right,
                                              static_cast<float>(*height)));
    }

    const auto preedit = layout_preedit(left + measure_to(cursor_byte()));
    const auto shown = display_with_preedit();

    SkPaint text_paint;
    text_paint.setAntiAlias(true);
    text_paint.setColor(detail::sk_color(*color, ctx.opacity));
    if (!composed_ || composed_->text != shown)
    {
        const_cast<text_input*>(this)->reshape();
    }
    const auto* blob = composed_->line.blob.get();
    if (blob)
    {
        ctx.canvas->drawTextBlob(blob, left, baseline, text_paint);
    }

    if (has_selection() && preedit_text->empty())
    {
        const auto selection_rect =
            SkRect::MakeLTRB(left + measure_to(selection_low()), top,
                             left + measure_to(selection_high()), bottom);
        SkPaint selection_paint;
        selection_paint.setColor(
            detail::sk_color(*selection_color, ctx.opacity));
        ctx.canvas->drawRect(selection_rect, selection_paint);

        ctx.canvas->save();
        ctx.canvas->clipRect(selection_rect);
        SkPaint selected_paint = text_paint;
        selected_paint.setColor(
            detail::sk_color(*selected_text_color, ctx.opacity));
        if (blob)
        {
            ctx.canvas->drawTextBlob(blob, left, baseline, selected_paint);
        }
        ctx.canvas->restore();
    }

    if (!preedit_text->empty())
    {
        SkPaint underline_paint;
        underline_paint.setColor(detail::sk_color(*color, ctx.opacity));
        underline_paint.setStrokeWidth(1.0f);
        ctx.canvas->drawLine(preedit.left, bottom, preedit.right, bottom,
                             underline_paint);
        if (preedit.selection_right > preedit.selection_left)
        {
            SkPaint selection_paint;
            selection_paint.setColor(
                detail::sk_color(*selection_color, ctx.opacity));
            ctx.canvas->drawRect(SkRect::MakeLTRB(preedit.selection_left, top,
                                                  preedit.selection_right,
                                                  bottom),
                                 selection_paint);
        }
    }

    if (caret_painted())
    {
        const float caret_top = top + 2.0f;
        const float caret_bottom =
            std::max(caret_top + 1.0f, top + std::ceil(line_height()) - 2.0f);
        SkPaint caret_paint;
        caret_paint.setColor(detail::sk_color(*color, ctx.opacity));
        caret_paint.setStrokeWidth(cursor_width);
        ctx.canvas->drawLine(preedit.selection_left, caret_top,
                             preedit.selection_left, caret_bottom, caret_paint);
    }
    ctx.canvas->restore();
}

bool text_input::handle_key_press(key_event& ev)
{
    const bool extend =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    const bool ctrl =
        (ev.modifiers & key_modifiers::control) != key_modifiers::none;
    switch (ev.key)
    {
    // Like QQuickTextInput, Ctrl+Home/End (document moves) do nothing in a
    // single-line field.
    case key_code::home:
        if (ctrl)
        {
            return false;
        }
        move_cursor(0, extend);
        return true;

    case key_code::end:
        if (ctrl)
        {
            return false;
        }
        move_cursor(text->size(), extend);
        return true;

    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
        // Like QML, the key itself stays unaccepted and reaches the parents.
        // QQuickTextInput emits editingFinished before accepted.
        if (make_acceptable())
        {
            auto self = item::tracking_from(this);
            editing_finished();
            if (self)
            {
                accepted();
            }
        }
        return false;

    default:
        return text_editor::handle_key_press(ev);
    }
}

std::string text_input::normalize_assigned_text(std::string value) const
{
    if (mask_)
    {
        return mask_->format(value);
    }
    return truncate_to_utf16(value, *maximum_length);
}

std::size_t text_input::cursor_after_assignment() const
{
    if (!mask_)
    {
        return text_editor::cursor_after_assignment();
    }
    const auto blank = mask_->first_blank(*text);
    std::size_t bytes = 0;
    for (std::size_t i = 0; i < blank && bytes < text->size(); ++i)
    {
        bytes = utf8::next_codepoint(*text, bytes);
    }
    return bytes;
}

std::string text_input::prepare_insertion(std::string value,
                                          std::size_t replaced_bytes) const
{
    const int replaced =
        utf8::utf16_length(text->substr(selection_low(), replaced_bytes));
    return truncate_to_utf16(value, *maximum_length - *length + replaced);
}

circle::input_method_hints text_input::effective_input_method_hints() const
{
    auto hints = *input_method_hints;
    if (*echo_mode == password || *echo_mode == no_echo)
    {
        hints |= circle::input_method_hints::hidden_text;
    }
    else if (*echo_mode == password_echo_on_edit)
    {
        hints = hints & static_cast<circle::input_method_hints>(
                            ~static_cast<std::uint32_t>(
                                circle::input_method_hints::hidden_text));
    }
    if (*echo_mode != normal)
    {
        hints |= circle::input_method_hints::no_auto_uppercase |
                 circle::input_method_hints::no_predictive_text |
                 circle::input_method_hints::sensitive_data;
    }
    return hints;
}

bool text_input::reveals_text() const
{
    return echo_mode == normal;
}

void text_input::before_user_insertion()
{
    if (echo_mode == password_echo_on_edit && !password_echo_editing_)
    {
        password_echo_editing_ = true;
        clear();
    }
}

void text_input::after_user_edit()
{
    text_edited();
}

void text_input::on_focus_lost()
{
    password_echo_editing_ = false;
}

void text_input::ensure_visible(int position)
{
    const float available = text_area_width();
    const float x = measure_to(to_bytes(position));
    if (x - scroll_ >= available)
    {
        scroll_ = x - available;
    }
    else if (x < scroll_)
    {
        scroll_ = x;
    }
    scroll_ = std::max(0.0f, scroll_);
    refresh_cursor();
}

rect text_input::caret_rectangle() const
{
    const float caret_x =
        layout_preedit(text_left() + measure_to(cursor_byte())).selection_left;
    return {caret_x, text_top(), cursor_width, line_height()};
}

rect text_input::byte_rectangle(std::size_t byte) const
{
    return {text_left() + measure_to(byte), text_top(), cursor_width,
            line_height()};
}

std::size_t text_input::byte_at(float x, float /*y*/) const
{
    if (!committed_)
    {
        const_cast<text_input*>(this)->reshape();
    }
    const auto& carets = committed_->line.carets;
    const float local_x = x - text_left();
    // Masked display shows one code point per grapheme cluster; otherwise
    // display code points are the source's, and carets stop at clusters.
    const auto& starts = source_graphemes();
    const bool masked = masks_text() && echo_mode != no_echo;
    std::size_t best = 0;
    float best_distance = std::numeric_limits<float>::max();
    if (masked)
    {
        for (std::size_t index = 0;
             index < carets.size() && index < starts.size(); ++index)
        {
            const float distance = std::abs(local_x - carets[index]);
            if (distance < best_distance)
            {
                best = starts[index];
                best_distance = distance;
            }
        }
        return best;
    }
    const auto& value = *text;
    std::size_t index = 0;
    for (std::size_t offset = 0; index < carets.size();
         offset = utf8::next_codepoint(value, offset), ++index)
    {
        const bool stop =
            std::binary_search(starts.begin(), starts.end(), offset);
        const float distance = std::abs(local_x - carets[index]);
        if (stop && distance < best_distance)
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

    // One mask per grapheme cluster, the unit carets stop at.
    const auto& starts = source_graphemes();
    const auto masked = static_cast<std::size_t>(
        std::lower_bound(starts.begin(), starts.end() - 1, source_bytes) -
        starts.begin());
    std::string result;
    const auto mask = mask_character();
    result.reserve(masked * mask.size());
    for (std::size_t index = 0; index < masked; ++index)
    {
        result += mask;
    }
    return result;
}

const std::vector<std::size_t>& text_input::source_graphemes() const
{
    if (graphemes_.empty() || grapheme_source_ != *text)
    {
        grapheme_source_ = *text;
        graphemes_.clear();
        const auto flags = detail::segment_text(grapheme_source_);
        for (std::size_t offset = 0; offset < grapheme_source_.size(); ++offset)
        {
            if (flags[offset] & detail::grapheme_start)
            {
                graphemes_.push_back(offset);
            }
        }
        graphemes_.push_back(grapheme_source_.size());
    }
    return graphemes_;
}

std::string text_input::display_with_preedit() const
{
    const auto committed = display_to(text->size());
    if (preedit_text->empty() || echo_mode == no_echo)
    {
        return committed;
    }

    std::string composition = *preedit_text;
    if (masks_text())
    {
        composition.clear();
        const auto mask = mask_character();
        for (std::size_t offset{}; offset < preedit_text->size();)
        {
            offset = utf8::next_codepoint(*preedit_text, offset);
            composition += mask;
        }
    }
    const auto prefix = display_to(cursor_byte());
    return prefix + composition + committed.substr(prefix.size());
}

text_input::preedit_layout text_input::layout_preedit(float left) const
{
    preedit_layout result{left, left, left, left};
    if (preedit_text->empty() || echo_mode == no_echo)
    {
        return result;
    }

    const auto full = display_with_preedit();
    const auto prefix = display_to(cursor_byte());
    const auto composition = full.substr(
        prefix.size(), full.size() - display_to(text->size()).size());
    // A masked composition has one mask per code point, so its byte offsets
    // are scaled from the original composition by code point count.
    const auto display_bytes = [&](std::size_t source_bytes) {
        if (!masks_text())
        {
            return source_bytes;
        }
        const auto mask_size = mask_character().size();
        std::size_t codepoints{};
        for (std::size_t offset{}; offset < source_bytes; ++codepoints)
        {
            offset = utf8::next_codepoint(*preedit_text, offset);
        }
        return codepoints * mask_size;
    };
    const float origin = composed_caret(prefix.size());
    const auto width_to = [&](std::size_t source_bytes) {
        return left +
               composed_caret(prefix.size() + display_bytes(source_bytes)) -
               origin;
    };
    const auto selection = preedit_selection_bytes();
    result.selection_left = width_to(selection.first);
    result.selection_right = width_to(selection.second);
    result.right = width_to(preedit_text->size());
    return result;
}

void text_input::reshape()
{
    const auto sk_font = detail::make_sk_font(font);
    const auto make = [&](std::string value) {
        auto result = std::make_unique<shaped_display>();
        for (std::size_t offset = 0; offset < value.size();
             offset = utf8::next_codepoint(value, offset))
        {
            result->offsets.push_back(offset);
        }
        result->offsets.push_back(value.size());
        if (sk_font)
        {
            // Like QQuickTextInput, line breaks stay in the text but take no
            // space on the single line; a zero-width space keeps the code
            // point count, so carets still match the source.
            std::string shaped;
            shaped.reserve(value.size());
            for (const char unit : value)
            {
                if (unit == '\n' || unit == '\r')
                {
                    shaped += "\xe2\x80\x8b";
                }
                else
                {
                    shaped += unit;
                }
            }
            result->line = detail::shape_line(shaped, *sk_font,
                                              detail::is_right_to_left(shaped));
        }
        else
        {
            result->line.carets.assign(result->offsets.size(), 0.0f);
        }
        result->text = std::move(value);
        return result;
    };
    committed_ = make(display_to(text->size()));
    composed_ = make(display_with_preedit());
}

namespace {

float caret_of(const std::string& text, const std::vector<std::size_t>& offsets,
               const std::vector<float>& carets, std::size_t bytes)
{
    if (offsets.empty() || carets.empty())
    {
        return 0.0f;
    }
    bytes = std::min(bytes, text.size());
    const auto index = static_cast<std::size_t>(
        std::lower_bound(offsets.begin(), offsets.end(), bytes) -
        offsets.begin());
    return carets[std::min(index, carets.size() - 1)];
}

} // namespace

float text_input::measure_to(std::size_t source_bytes) const
{
    if (!committed_)
    {
        const_cast<text_input*>(this)->reshape();
    }
    std::size_t display = std::min(source_bytes, text->size());
    if (echo_mode == no_echo)
    {
        display = 0;
    }
    else if (masks_text())
    {
        const auto& starts = source_graphemes();
        const auto masked = static_cast<std::size_t>(
            std::lower_bound(starts.begin(), starts.end() - 1, display) -
            starts.begin());
        display = masked * mask_character().size();
    }
    return caret_of(committed_->text, committed_->offsets,
                    committed_->line.carets, display);
}

float text_input::composed_caret(std::size_t display_bytes) const
{
    if (!composed_)
    {
        const_cast<text_input*>(this)->reshape();
    }
    return caret_of(composed_->text, composed_->offsets, composed_->line.carets,
                    display_bytes);
}

float text_input::line_height() const
{
    const auto sk_font = detail::make_sk_font(font);
    if (!sk_font)
    {
        return 0.0f;
    }
    SkFontMetrics metrics{};
    sk_font->getMetrics(&metrics);
    return detail::line_height_of(metrics);
}

float text_input::text_area_width() const
{
    return std::max(
        0.0f, static_cast<float>(*width - *left_padding - *right_padding));
}

float text_input::text_left() const
{
    const float available = text_area_width();
    const float used = static_cast<float>(*content_width);
    float offset = -scroll_;
    if (!*auto_scroll || used <= available)
    {
        switch (*effective_horizontal_alignment)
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

void text_input::update_baseline()
{
    baseline_offset = text_top() + ascent_;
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

void text_input::relayout()
{
    display_text.set(display_with_preedit());
    reshape();
    SkFontMetrics metrics{};
    if (const auto sk_font = detail::make_sk_font(font))
    {
        sk_font->getMetrics(&metrics);
    }
    ascent_ = -metrics.fAscent;
    set_content_width(static_cast<unit>(composed_->line.width));
    set_content_height(static_cast<unit>(line_height()));
    publish_implicit_size(*content_width + *left_padding + *right_padding,
                          *content_height + *top_padding + *bottom_padding);
    update_baseline();
    update_scroll();
}

void text_input::update_scroll()
{
    const float available = text_area_width();
    const float used = static_cast<float>(*content_width);
    if (!*auto_scroll || used <= available)
    {
        scroll_ = 0;
        return;
    }
    // As in QQuickTextInput, the caret may sit on the right edge of the
    // text area, so a zero-width input shows it at the left padding.
    const float caret_x =
        layout_preedit(measure_to(cursor_byte())).selection_left;
    if (caret_x - scroll_ >= available)
    {
        scroll_ = caret_x - available;
    }
    else if (caret_x < scroll_)
    {
        scroll_ = caret_x;
    }
    scroll_ = std::clamp(scroll_, 0.0f, used - available);
}

void text_input::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::editable_text;
    description.value = reveals_text() ? *text : *display_text;
    description.states |=
        read_only ? accessible_state::read_only : accessible_state::editable;
    if (*echo_mode != normal)
    {
        description.states |= accessible_state::password;
    }
    description.actions |= accessible_action::set_focus;
}

} // namespace circle
