#include <circle/accessibility.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <private/gfx.hpp>

#include "private/display_text.hpp"
#include "private/text_capitalization.hpp"
#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>
#include <include/core/SkTextBlob.h>

#include <cmath>
#include <limits>

namespace circle {

namespace {

// QTextOption's default tab stop distance, which QQuickText keeps.
constexpr float tab_stop_distance = 80;

runtime* owner_runtime(text& value)
{
    if (auto* owner = value.scene())
    {
        return &owner->runtime_service();
    }
    return runtime::current();
}

detail::text_wrap to_text_wrap(text::wrap_mode_t mode)
{
    switch (mode)
    {
    case text::word_wrap:
        return detail::text_wrap::word;
    case text::wrap_anywhere:
        return detail::text_wrap::anywhere;
    case text::wrap:
        return detail::text_wrap::word_or_anywhere;
    case text::no_wrap:
        break;
    }
    return detail::text_wrap::none;
}

} // namespace

text_item::text_item()
{
    auto on_text_change = [this] { recalculate_size(); };
    font.value_changed.connect(on_text_change);
    text.value_changed().connect(on_text_change);
    wrap_mode.value_changed().connect(on_text_change);
    font_size_mode.value_changed().connect(on_text_change);
    minimum_pixel_size.value_changed().connect(on_text_change);
    minimum_point_size.value_changed().connect(on_text_change);
    maximum_line_count.value_changed().connect(on_text_change);
    elide.value_changed().connect(on_text_change);
    width.value_changed().connect([this] {
        if (wrap_mode != no_wrap || font_size_mode != fixed_size ||
            elide != elide_none)
        {
            recalculate_size();
        }
    });
    height.value_changed().connect([this] {
        update_baseline();
        if (font_size_mode == vertical_fit || font_size_mode == fit ||
            elide == elide_right)
        {
            recalculate_size();
        }
    });
    horizontal_alignment.value_changed().connect(
        [this] { update_effective_alignment(); });
    align_by_text_direction.value_changed().connect(
        [this] { update_effective_alignment(); });
    redraw_on(effective_horizontal_alignment, vertical_alignment, style,
              style_color);
    vertical_alignment.value_changed().connect([this] { update_baseline(); });
    color.value_changed().connect([this] { redraw(); });
    recalculate_size();
}

text_item::~text_item() = default;

void text_item::draw(gfx::context ctx)
{
    auto* runtime =
        gfx::runtime_of(ctx) ? gfx::runtime_of(ctx) : owner_runtime(*this);
    if (!runtime || !ctx.canvas || visible_line_count_ == 0)
    {
        return;
    }

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        return;
    }

    const circle::color c = color;
    f.size = render_font_size_;
    const SkFont skFont = detail::make_sk_font(f);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const float line_height = detail::line_height_of(metrics);
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    paint.setAntiAlias(true);

    float y = baseline + vertical_offset();
    for (std::size_t index = 0; index < visible_line_count_; ++index)
    {
        const bool elided = elided_line_ && index + 1 == visible_line_count_;
        const auto& layout = elided ? *elided_line_ : *layout_;
        const auto layout_line = elided ? 0 : index;
        const float lw = layout.line(layout_line).width;
        const auto alignment = *effective_horizontal_alignment;
        const float x = alignment == align_right     ? *width - lw
                        : alignment == align_hcenter ? (*width - lw) / 2
                                                     : 0;
        const auto draw_line = [&](float dy, const SkPaint& line_paint) {
            layout.for_each_run(layout_line, [&](const SkTextBlob& blob,
                                                 float run_x) {
                ctx.canvas->drawTextBlob(&blob, x + run_x, y + dy, line_paint);
            });
        };
        if (style != normal)
        {
            SkPaint decoration = paint;
            const circle::color shade = *style_color;
            decoration.setColor(
                SkColorSetARGB(gfx::apply_opacity(shade.a, ctx.opacity),
                               shade.r, shade.g, shade.b));
            if (style == outline)
            {
                decoration.setStyle(SkPaint::kStroke_Style);
                decoration.setStrokeWidth(2);
            }
            const float offset = style == raised ? 1 : style == sunken ? -1 : 0;
            draw_line(offset, decoration);
        }
        draw_line(0, paint);

        if (font.underline || font.strikeout)
        {
            auto draw_decoration = [&](float raw_pos, float raw_thickness) {
                const float thickness =
                    std::max(1.0f, std::round(raw_thickness));
                const float top = std::round(raw_pos - thickness * 0.5f);
                ctx.canvas->drawRect(
                    SkRect::MakeLTRB(x, top, x + lw, top + thickness), paint);
            };
            if (font.underline)
            {
                draw_decoration(y + metrics.fUnderlinePosition,
                                metrics.fUnderlineThickness);
            }
            if (font.strikeout)
            {
                draw_decoration(y + metrics.fStrikeoutPosition,
                                metrics.fStrikeoutThickness);
            }
        }

        y += line_height;
    }
}

void text_item::recalculate_size()
{
    auto* runtime = owner_runtime(*this);
    if (!runtime)
    {
        text_height_ = {};
        implicit_width = implicit_height = {};
        layout_.reset();
        visible_line_count_ = 0;
        elided_line_.reset();
        line_count.set(1);
        truncated.set(false);
        return;
    }
    // implicit_width, assigned below, feeds back into width via BIND_EQ when
    // width isn't explicitly set. Without this guard that would re-enter
    // here synchronously (mirrors QQuickTextPrivate::updateSizeRecursionGuard).
    if (recalculating_)
    {
        return;
    }
    recalculating_ = true;
    display_text_ = detail::capitalize_text(detail::display_text(*text),
                                            *font.capitalization);
    right_to_left_ = detail::is_right_to_left(display_text_);
    update_effective_alignment();

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        text_height_ = {};
        implicit_width = implicit_height = {};
        layout_.reset();
        elided_line_.reset();
        visible_line_count_ = 0;
        line_count.set(1);
        truncated.set(false);
        recalculating_ = false;
        return;
    }

    // A width or height that follows the implicit size changes only after the
    // text was laid out for the previous one. The limit guards against a size
    // that never settles.
    constexpr int maximum_passes = 5;
    for (int pass = 0; pass < maximum_passes && update_layout(f); ++pass)
    {
    }
    // As in QML, empty text is still one line high.
    line_count.set(text->empty() ? 1 : static_cast<int>(visible_line_count_));
    truncated.set(text_left_out_);

    recalculating_ = false;
    update_baseline();
    redraw();
}

bool text_item::update_layout(gfx::font_context f)
{
    const float available_width = *width;
    const float available_height = *height;
    // A zero or negative width lays the text out unwrapped
    // (QQuickTextPrivate::setupTextLayout wraps only at width > 0).
    const float wrap_width = wrap_mode != no_wrap && available_width > 0
                                 ? available_width
                                 : std::numeric_limits<float>::infinity();
    SkFont skFont = detail::make_sk_font(f);
    render_font_size_ = f.size;
    if (font_size_mode != fixed_size && !text->empty())
    {
        const float minimum = std::min(
            f.size, std::max(1.f, *font.pixel_size > 0
                                      ? static_cast<float>(*minimum_pixel_size)
                                      : *minimum_point_size * (96.f / 72.f)));
        const auto fits = [&](float size) {
            skFont.setSize(size);
            detail::text_layout layout;
            layout.layout(display_text_, skFont,
                          font_size_mode == horizontal_fit
                              ? detail::text_wrap::none
                              : to_text_wrap(*wrap_mode),
                          wrap_width, tab_stop_distance);
            SkFontMetrics metrics;
            skFont.getMetrics(&metrics);
            const float h =
                layout.line_count() * detail::line_height_of(metrics);
            return (font_size_mode == vertical_fit ||
                    layout.content_width() <= available_width) &&
                   (font_size_mode == horizontal_fit || h <= available_height);
        };
        float lower = f.size;
        if (!fits(f.size))
        {
            lower = minimum;
            float upper = f.size;
            for (int iteration = 0; iteration < 16; ++iteration)
            {
                const float candidate = (lower + upper) / 2;
                if (fits(candidate))
                {
                    lower = candidate;
                }
                else
                {
                    upper = candidate;
                }
            }
        }
        render_font_size_ = lower;
        skFont.setSize(render_font_size_);
    }
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    ascent_ = -metrics.fAscent;
    const float line_height = detail::line_height_of(metrics);

    layout_ = std::make_unique<detail::text_layout>();
    layout_->layout(display_text_, skFont, to_text_wrap(*wrap_mode), wrap_width,
                    tab_stop_distance);
    std::size_t lines = layout_->line_count();
    if (*maximum_line_count > 0)
    {
        lines = std::min(lines, static_cast<std::size_t>(*maximum_line_count));
    }
    // Without elision the implicit width comes from the unwrapped lines that
    // remain visible, as in QQuickText without a wrapping width.
    const bool elides_lines = elide == elide_right;
    const auto natural_w =
        static_cast<unit>(elides_lines || lines == layout_->line_count()
                              ? layout_->natural_width()
                              : layout_->natural_width_of_paragraphs(lines));

    std::size_t visible = lines;
    if (elide != elide_none && available_width <= 0)
    {
        visible = 0;
    }
    else if (elides_lines)
    {
        const float fitting =
            std::max(1.0f, std::floor(available_height / line_height + 0.001f));
        if (available_height <= 0)
        {
            visible = 0;
        }
        else if (fitting < static_cast<float>(lines))
        {
            visible = static_cast<std::size_t>(fitting);
        }
    }
    if (text->empty())
    {
        visible = 0;
    }
    visible_line_count_ = visible;
    text_left_out_ = !text->empty() && visible < layout_->line_count();
    elide_last_line(skFont, available_width);

    text_height_ =
        static_cast<unit>(std::max<std::size_t>(visible, 1) * line_height);
    implicit_width = natural_w;
    implicit_height = static_cast<unit>(lines * line_height);

    const bool uses_width = wrap_mode != no_wrap ||
                            font_size_mode != fixed_size || elide != elide_none;
    const bool uses_height =
        font_size_mode == vertical_fit || font_size_mode == fit || elides_lines;
    return (uses_width && *width != available_width) ||
           (uses_height && *height != available_height);
}

void text_item::elide_last_line(const SkFont& skFont, float available_width)
{
    elided_line_.reset();
    if (elide == elide_none || visible_line_count_ == 0)
    {
        return;
    }
    const auto last = visible_line_count_ - 1;
    const auto line = layout_->line(last);
    auto end = line.end;
    std::string source;
    if (text_left_out_)
    {
        if (elide != elide_right)
        {
            return;
        }
        // Like QQuickText, a wrapped line is elided together with the next
        // one, while a complete paragraph gets an ellipsis appended.
        if (line.wrapped)
        {
            end = layout_->line(last + 1).end;
        }
        source = display_text_.substr(line.start, end - line.start);
        if (!line.wrapped)
        {
            source += detail::ellipsis_for(skFont);
        }
    }
    else
    {
        if (layout_->line_count() != 1 ||
            !detail::exceeds_width(layout_->natural_width(), available_width))
        {
            return;
        }
        source = display_text_;
        text_left_out_ = true;
    }

    const auto mode = elide == elide_left     ? detail::text_elide::left
                      : elide == elide_middle ? detail::text_elide::middle
                                              : detail::text_elide::right;
    elided_line_ = std::make_unique<detail::text_layout>();
    elided_line_->layout(detail::elide_text(source, skFont, available_width,
                                            mode, tab_stop_distance)
                             .text,
                         skFont, detail::text_wrap::none, 0, tab_stop_distance);
}

float text_item::vertical_offset() const
{
    switch (*vertical_alignment)
    {
    case align_bottom:
        return *height - text_height_;
    case align_vcenter:
        return (*height - text_height_) / 2;
    case align_top:
        break;
    }
    return 0;
}

void text_item::update_baseline()
{
    if (!recalculating_)
    {
        baseline_offset = vertical_offset() + ascent_;
    }
}

void text_item::update_effective_alignment()
{
    const bool mirrored = align_by_text_direction && right_to_left_ &&
                          horizontal_alignment == align_left;
    effective_horizontal_alignment.set(mirrored ? align_right
                                                : *horizontal_alignment);
}

void text_item::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::static_text;
    description.name = *text;
}

} // namespace circle
