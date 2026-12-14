#include <circle/accessibility.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <private/gfx.hpp>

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
    value.value_changed().connect(on_text_change);
    wrap_mode.value_changed().connect(on_text_change);
    font_size_mode.value_changed().connect(on_text_change);
    minimum_pixel_size.value_changed().connect(on_text_change);
    minimum_point_size.value_changed().connect(on_text_change);
    maximum_line_count.value_changed().connect(on_text_change);
    width.value_changed().connect([this] {
        if (wrap_mode != no_wrap || font_size_mode != fixed_size)
        {
            recalculate_size();
        }
    });
    height.value_changed().connect([this] {
        if (font_size_mode == vertical_fit || font_size_mode == fit)
        {
            recalculate_size();
        }
    });
    horizontal_alignment.value_changed().connect([this] {
        explicit_horizontal_alignment_ = true;
        update_effective_alignment();
    });
    redraw_on(effective_horizontal_alignment, vertical_alignment, style,
              style_color);
    color.value_changed().connect([this] { redraw(); });
    recalculate_size();
}

text_item::~text_item() = default;

void text_item::draw(gfx::context ctx)
{
    auto* runtime =
        ctx.runtime_service ? ctx.runtime_service : owner_runtime(*this);
    if (!runtime || !ctx.canvas || text_width_ == 0 || text_height_ == 0)
    {
        return;
    }

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        return;
    }

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), render_font_size_);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const float line_height = detail::line_height_of(metrics);
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    paint.setAntiAlias(true);

    const float vertical_offset =
        vertical_alignment == align_bottom    ? *height - text_height_
        : vertical_alignment == align_vcenter ? (*height - text_height_) / 2
                                              : 0;
    float y = baseline + vertical_offset;
    for (std::size_t index = 0; index < visible_line_count_; ++index)
    {
        const float lw = layout_->line(index).width;
        const auto alignment = *effective_horizontal_alignment;
        const float x = alignment == align_right     ? *width - lw
                        : alignment == align_hcenter ? (*width - lw) / 2
                                                     : 0;
        const auto draw_line = [&](float dy, const SkPaint& line_paint) {
            layout_->for_each_run(index, [&](const SkTextBlob& blob,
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
        text_width_ = text_height_ = {};
        implicit_width = implicit_height = {};
        layout_.reset();
        visible_line_count_ = 0;
        line_count.set(1);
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
    display_text_ = detail::capitalize_text(*text, *font.capitalization);
    right_to_left_ = detail::is_right_to_left(display_text_);
    update_effective_alignment();

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        text_width_ = text_height_ = {};
        implicit_width = implicit_height = {};
        layout_.reset();
        visible_line_count_ = 0;
        line_count.set(1);
        recalculating_ = false;
        return;
    }

    // A zero or negative width lays the text out unwrapped
    // (QQuickTextPrivate::setupTextLayout wraps only at width > 0).
    const float wrap_width = wrap_mode != no_wrap && *width > 0
                                 ? static_cast<float>(*width)
                                 : std::numeric_limits<float>::infinity();
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    render_font_size_ = f.size;
    if (font_size_mode != fixed_size && !value->empty())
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
                    layout.content_width() <= *width) &&
                   (font_size_mode == horizontal_fit || h <= *height);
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
    const float line_height = detail::line_height_of(metrics);

    layout_.reset();
    unit natural_w{};
    std::size_t visible_lines = 0;
    if (!value->empty())
    {
        layout_ = std::make_unique<detail::text_layout>();
        layout_->layout(display_text_, skFont, to_text_wrap(*wrap_mode),
                        wrap_width, tab_stop_distance);
        visible_lines = layout_->line_count();
        natural_w = static_cast<unit>(layout_->natural_width());
        if (*maximum_line_count > 0 &&
            visible_lines > static_cast<std::size_t>(*maximum_line_count))
        {
            // The implicit width comes from the unwrapped lines that remain
            // visible, as in QQuickText without a wrapping width.
            visible_lines = static_cast<std::size_t>(*maximum_line_count);
            natural_w = static_cast<unit>(
                layout_->natural_width_of_paragraphs(visible_lines));
        }
    }
    visible_line_count_ = visible_lines;

    text_width_ = natural_w;
    // As in QML, empty text is still one line high.
    const std::size_t visual_lines = std::max<std::size_t>(visible_lines, 1);
    text_height_ = static_cast<unit>(visual_lines * line_height);

    line_count.set(static_cast<int>(visual_lines));
    implicit_width = natural_w;
    implicit_height = text_height_;

    recalculating_ = false;
    redraw();
}

void text_item::reset_horizontal_alignment()
{
    explicit_horizontal_alignment_ = false;
    update_effective_alignment();
}

void text_item::update_effective_alignment()
{
    effective_horizontal_alignment.set(!explicit_horizontal_alignment_ &&
                                               right_to_left_
                                           ? align_right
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
