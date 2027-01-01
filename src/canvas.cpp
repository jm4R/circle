#include <circle/canvas.hpp>

#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/gfx.hpp"
#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPath.h>
#include <include/core/SkPathBuilder.h>
#include <include/core/SkPicture.h>
#include <include/core/SkPictureRecorder.h>
#include <include/core/SkRRect.h>
#include <include/core/SkShader.h>
#include <include/core/SkTextBlob.h>
#include <include/effects/SkDashPathEffect.h>
#include <include/effects/SkGradient.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace circle {

namespace {

SkColor4f sk_color4(color value, float alpha)
{
    return {value.r / 255.f, value.g / 255.f, value.b / 255.f,
            value.a / 255.f * std::clamp(alpha, 0.f, 1.f)};
}

bool all_finite(std::initializer_list<float> values)
{
    return std::ranges::all_of(
        values, [](float value) { return std::isfinite(value); });
}

SkPaint::Cap to_skia(shape_path::cap_style_t style)
{
    switch (style)
    {
    case shape_path::flat_cap:
        return SkPaint::kButt_Cap;
    case shape_path::round_cap:
        return SkPaint::kRound_Cap;
    case shape_path::square_cap:
        break;
    }
    return SkPaint::kSquare_Cap;
}

SkPaint::Join to_skia(shape_path::join_style_t style)
{
    switch (style)
    {
    case shape_path::miter_join:
        return SkPaint::kMiter_Join;
    case shape_path::round_join:
        return SkPaint::kRound_Join;
    case shape_path::bevel_join:
        break;
    }
    return SkPaint::kBevel_Join;
}

void apply_dash(SkPaint& paint, const canvas_state& state)
{
    auto pattern = state.line_dash;
    if (pattern.empty() ||
        std::ranges::any_of(pattern, [](float part) { return !(part >= 0); }) ||
        std::ranges::all_of(pattern, [](float part) { return part == 0; }))
    {
        return;
    }
    // An odd number of lengths repeats once, as in HTML.
    if (pattern.size() % 2 != 0)
    {
        const auto once = pattern;
        pattern.insert(pattern.end(), once.begin(), once.end());
    }
    for (auto& part : pattern)
    {
        part *= state.line_width;
    }
    paint.setPathEffect(
        SkDashPathEffect::Make(SkSpan(pattern.data(), pattern.size()),
                               state.line_dash_offset * state.line_width));
}

} // namespace

struct context_2d::impl
{
    struct saved
    {
        canvas_state state;
        SkMatrix matrix;
    };

    SkCanvas& target;
    runtime& services;
    bool antialias{};
    // The path in the current coordinates.
    SkPathBuilder path;
    SkMatrix matrix;
    std::vector<saved> stack;
    bool erases{};

    // Changing the coordinates leaves the points added so far in place.
    void change_matrix(const SkMatrix& next)
    {
        const auto inverse = next.invert();
        if (!inverse)
        {
            return;
        }
        path.transform(SkMatrix::Concat(*inverse, matrix));
        matrix = next;
        target.setMatrix(SkM44{matrix});
    }

    void concat(const SkMatrix& change)
    {
        change_matrix(SkMatrix::Concat(matrix, change));
    }

    bool started() const { return path.getLastPt().has_value(); }

    SkPath filled_path(shape_path::fill_rule_t rule) const
    {
        auto result = path.snapshot();
        result.setFillType(rule == shape_path::odd_even_fill
                               ? SkPathFillType::kEvenOdd
                               : SkPathFillType::kWinding);
        return result;
    }

    SkPaint make_paint(const canvas_style& style, float alpha) const
    {
        SkPaint paint;
        paint.setAntiAlias(antialias);
        if (const auto* plain = std::get_if<color>(&style))
        {
            paint.setColor4f(sk_color4(*plain, alpha));
            return paint;
        }
        const auto& gradient = std::get<canvas_gradient>(style);
        std::vector<SkColor4f> colors;
        std::vector<float> positions;
        for (const auto& stop : gradient.stops_)
        {
            colors.push_back(sk_color4(stop.color, alpha));
            positions.push_back(stop.position);
        }
        const SkGradient description{
            SkGradient::Colors{SkSpan(colors.data(), colors.size()),
                               SkSpan(positions.data(), positions.size()),
                               SkTileMode::kClamp},
            {}};
        const std::array points{SkPoint{gradient.start_.x, gradient.start_.y},
                                SkPoint{gradient.end_.x, gradient.end_.y}};
        auto shader =
            colors.empty() ? nullptr
            : gradient.radial_
                ? SkShaders::TwoPointConicalGradient(
                      points[0], gradient.start_radius_, points[1],
                      gradient.end_radius_, description)
                : SkShaders::LinearGradient(points.data(), description);
        // As in HTML, a gradient without stops or length draws nothing.
        paint.setColor(shader ? SK_ColorBLACK : SK_ColorTRANSPARENT);
        paint.setShader(std::move(shader));
        return paint;
    }

    SkPaint make_stroke_paint(const canvas_state& state) const
    {
        auto paint = make_paint(state.stroke_style, state.global_alpha);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(state.line_width);
        paint.setStrokeCap(to_skia(state.line_cap));
        paint.setStrokeJoin(to_skia(state.line_join));
        paint.setStrokeMiter(state.miter_limit);
        apply_dash(paint, state);
        return paint;
    }

    std::optional<SkFont> make_font(const canvas_font& source) const
    {
        circle::font descriptor;
        descriptor.family = source.family;
        descriptor.pixel_size = std::max(1, source.pixel_size);
        descriptor.weight = source.weight;
        descriptor.italic = source.italic;
        const auto found = services.fonts().get(descriptor);
        if (!found.typeface)
        {
            return std::nullopt;
        }
        return detail::make_sk_font(found);
    }
};

struct canvas::recording
{
    sk_sp<SkPicture> picture;
    bool erases{};
};

canvas_gradient canvas_gradient::linear(float x0, float y0, float x1, float y1)
{
    canvas_gradient result;
    result.start_ = {x0, y0};
    result.end_ = {x1, y1};
    return result;
}

canvas_gradient canvas_gradient::radial(float x0, float y0, float r0, float x1,
                                        float y1, float r1)
{
    auto result = linear(x0, y0, x1, y1);
    result.start_radius_ = std::max(0.f, r0);
    result.end_radius_ = std::max(0.f, r1);
    result.radial_ = true;
    return result;
}

canvas_gradient& canvas_gradient::add_color_stop(float position,
                                                 circle::color color)
{
    position = std::clamp(position, 0.f, 1.f);
    const auto next =
        std::ranges::upper_bound(stops_, position, {}, &color_stop::position);
    stops_.insert(next, {position, color});
    return *this;
}

context_2d::context_2d(std::unique_ptr<impl> state) : impl_{std::move(state)} {}

context_2d::~context_2d() = default;

void context_2d::save()
{
    impl_->stack.push_back({*this, impl_->matrix});
    impl_->target.save();
}

void context_2d::restore()
{
    if (impl_->stack.empty())
    {
        return;
    }
    auto previous = std::move(impl_->stack.back());
    impl_->stack.pop_back();
    static_cast<canvas_state&>(*this) = std::move(previous.state);
    impl_->change_matrix(previous.matrix);
    impl_->target.restore();
}

void context_2d::translate(float x, float y)
{
    impl_->concat(SkMatrix::Translate(x, y));
}

void context_2d::scale(float x, float y)
{
    impl_->concat(SkMatrix::Scale(x, y));
}

void context_2d::rotate(float angle)
{
    impl_->concat(SkMatrix::RotateRad(angle));
}

void context_2d::shear(float horizontal, float vertical)
{
    impl_->concat(SkMatrix::Skew(horizontal, vertical));
}

void context_2d::transform(float a, float b, float c, float d, float e, float f)
{
    impl_->concat(SkMatrix::MakeAll(a, c, e, b, d, f, 0, 0, 1));
}

void context_2d::set_transform(float a, float b, float c, float d, float e,
                               float f)
{
    impl_->change_matrix(SkMatrix::MakeAll(a, c, e, b, d, f, 0, 0, 1));
}

void context_2d::reset_transform()
{
    impl_->change_matrix(SkMatrix::I());
}

void context_2d::begin_path()
{
    impl_->path.reset();
}

void context_2d::close_path()
{
    if (impl_->started())
    {
        impl_->path.close();
    }
}

void context_2d::move_to(float x, float y)
{
    if (all_finite({x, y}))
    {
        impl_->path.moveTo(x, y);
    }
}

void context_2d::line_to(float x, float y)
{
    if (!impl_->started())
    {
        move_to(x, y);
    }
    else if (all_finite({x, y}))
    {
        impl_->path.lineTo(x, y);
    }
}

void context_2d::quadratic_curve_to(float control_x, float control_y, float x,
                                    float y)
{
    if (!all_finite({control_x, control_y, x, y}))
    {
        return;
    }
    if (!impl_->started())
    {
        move_to(control_x, control_y);
    }
    impl_->path.quadTo(control_x, control_y, x, y);
}

void context_2d::bezier_curve_to(float control1_x, float control1_y,
                                 float control2_x, float control2_y, float x,
                                 float y)
{
    if (!all_finite({control1_x, control1_y, control2_x, control2_y, x, y}))
    {
        return;
    }
    if (!impl_->started())
    {
        move_to(control1_x, control1_y);
    }
    impl_->path.cubicTo(control1_x, control1_y, control2_x, control2_y, x, y);
}

void context_2d::arc(float x, float y, float radius, float start_angle,
                     float end_angle, bool anticlockwise)
{
    if (!all_finite({x, y, radius, start_angle, end_angle}) || radius < 0)
    {
        return;
    }
    constexpr float turn = 2 * std::numbers::pi_v<float>;
    float sweep = end_angle - start_angle;
    if (anticlockwise ? sweep <= -turn : sweep >= turn)
    {
        sweep = anticlockwise ? -turn : turn;
    }
    else
    {
        sweep = std::fmod(sweep, turn);
        if (anticlockwise ? sweep > 0 : sweep < 0)
        {
            sweep += anticlockwise ? -turn : turn;
        }
    }
    constexpr float degrees = 180 / std::numbers::pi_v<float>;
    const auto oval =
        SkRect::MakeLTRB(x - radius, y - radius, x + radius, y + radius);
    // Skia draws nothing for a full turn in one part.
    const bool continues = impl_->started();
    const float half = sweep / 2 * degrees;
    const float start = start_angle * degrees;
    impl_->path.arcTo(oval, start, half, !continues);
    impl_->path.arcTo(oval, start + half, half, false);
}

void context_2d::arc_to(float x1, float y1, float x2, float y2, float radius)
{
    if (!all_finite({x1, y1, x2, y2, radius}) || radius < 0)
    {
        return;
    }
    if (!impl_->started())
    {
        move_to(x1, y1);
    }
    impl_->path.arcTo(SkPoint{x1, y1}, SkPoint{x2, y2}, radius);
}

void context_2d::rect(float x, float y, float width, float height)
{
    if (!all_finite({x, y, width, height}))
    {
        return;
    }
    impl_->path.moveTo(x, y);
    impl_->path.lineTo(x + width, y);
    impl_->path.lineTo(x + width, y + height);
    impl_->path.lineTo(x, y + height);
    impl_->path.close();
}

void context_2d::rounded_rect(float x, float y, float width, float height,
                              float x_radius, float y_radius)
{
    if (all_finite({x, y, width, height, x_radius, y_radius}))
    {
        impl_->path.addRRect(SkRRect::MakeRectXY(
            SkRect::MakeXYWH(x, y, width, height).makeSorted(),
            std::max(0.f, x_radius), std::max(0.f, y_radius)));
    }
}

void context_2d::ellipse(float x, float y, float width, float height)
{
    if (all_finite({x, y, width, height}))
    {
        impl_->path.addOval(SkRect::MakeXYWH(x, y, width, height).makeSorted());
    }
}

void context_2d::fill()
{
    impl_->target.drawPath(impl_->filled_path(fill_rule),
                           impl_->make_paint(fill_style, global_alpha));
}

void context_2d::stroke()
{
    // Skia draws a hairline for a zero width.
    if (line_width > 0)
    {
        impl_->target.drawPath(impl_->path.snapshot(),
                               impl_->make_stroke_paint(*this));
    }
}

void context_2d::clip()
{
    impl_->target.clipPath(impl_->filled_path(fill_rule), impl_->antialias);
}

bool context_2d::is_point_in_path(float x, float y) const
{
    const auto inverse = impl_->matrix.invert();
    return inverse && impl_->filled_path(fill_rule).contains(
                          inverse->mapPoint(SkPoint{x, y}));
}

void context_2d::fill_rect(float x, float y, float width, float height)
{
    impl_->target.drawRect(SkRect::MakeXYWH(x, y, width, height).makeSorted(),
                           impl_->make_paint(fill_style, global_alpha));
}

void context_2d::stroke_rect(float x, float y, float width, float height)
{
    if (line_width > 0)
    {
        impl_->target.drawRect(
            SkRect::MakeXYWH(x, y, width, height).makeSorted(),
            impl_->make_stroke_paint(*this));
    }
}

void context_2d::clear_rect(float x, float y, float width, float height)
{
    SkPaint paint;
    paint.setAntiAlias(impl_->antialias);
    paint.setBlendMode(SkBlendMode::kClear);
    impl_->target.drawRect(SkRect::MakeXYWH(x, y, width, height).makeSorted(),
                           paint);
    impl_->erases = true;
}

void context_2d::fill_text(const std::string& text, float x, float y)
{
    draw_text(text, x, y, false);
}

void context_2d::stroke_text(const std::string& text, float x, float y)
{
    if (line_width > 0)
    {
        draw_text(text, x, y, true);
    }
}

void context_2d::draw_text(const std::string& text, float x, float y,
                           bool outline)
{
    const auto sk_font = impl_->make_font(font);
    if (!sk_font || text.empty())
    {
        return;
    }
    const auto line = detail::shape_label(text, *sk_font);
    if (!line->blob)
    {
        return;
    }
    const bool right_to_left = detail::is_right_to_left(text);
    const bool ends_at_x =
        text_align == canvas_text_align::right ||
        text_align ==
            (right_to_left ? canvas_text_align::start : canvas_text_align::end);
    if (text_align == canvas_text_align::center)
    {
        x -= line->width / 2;
    }
    else if (ends_at_x)
    {
        x -= line->width;
    }
    SkFontMetrics metrics{};
    sk_font->getMetrics(&metrics);
    switch (text_baseline)
    {
    case canvas_text_baseline::top:
    case canvas_text_baseline::hanging:
        y -= metrics.fAscent;
        break;
    case canvas_text_baseline::middle:
        y -= (metrics.fAscent + metrics.fDescent) / 2;
        break;
    case canvas_text_baseline::ideographic:
    case canvas_text_baseline::bottom:
        y -= metrics.fDescent;
        break;
    case canvas_text_baseline::alphabetic:
        break;
    }
    impl_->target.drawTextBlob(
        line->blob, x, y,
        outline ? impl_->make_stroke_paint(*this)
                : impl_->make_paint(fill_style, global_alpha));
}

float context_2d::measure_text(const std::string& text) const
{
    const auto sk_font = impl_->make_font(font);
    return sk_font ? detail::shape_label(text, *sk_font)->width : 0.f;
}

canvas::canvas() : recording_{std::make_unique<recording>()}
{
    const auto repaint = [this] { request_paint(); };
    width.value_changed() += repaint;
    height.value_changed() += repaint;
    antialiasing.value_changed() += repaint;
    set_polish_needed();
}

canvas::~canvas() = default;

void canvas::request_paint()
{
    paint_requested_ = true;
    set_polish_needed();
    redraw();
}

void canvas::polish()
{
    item::polish();
    auto* services = scene() ? &scene()->runtime_service() : runtime::current();
    // Fonts need a runtime.
    if (!paint_requested_ || !services)
    {
        return;
    }
    paint_requested_ = false;
    const auto bounds = SkRect::MakeWH(*width, *height);
    if (bounds.isEmpty())
    {
        *recording_ = {};
        return;
    }
    SkPictureRecorder recorder;
    auto* target = recorder.beginRecording(bounds);
    target->clipRect(bounds, *antialiasing);
    context_2d context{std::unique_ptr<context_2d::impl>{
        new context_2d::impl{*target, *services, *antialiasing}}};
    auto self = tracking_from(this);
    paint(context);
    if (!self)
    {
        return;
    }
    const bool erases = context.impl_->erases;
    *recording_ = {recorder.finishRecordingAsPicture(), erases};
    redraw();
}

void canvas::draw(gfx::context ctx)
{
    if (!ctx.canvas || !recording_->picture)
    {
        return;
    }
    // Erasing or blending with the opacity of the item affects only what the
    // canvas drew itself.
    const bool layered = recording_->erases || ctx.opacity < 1;
    if (layered)
    {
        const auto bounds = SkRect::MakeWH(*width, *height);
        ctx.canvas->saveLayerAlphaf(&bounds, ctx.opacity);
    }
    ctx.canvas->drawPicture(recording_->picture);
    if (layered)
    {
        ctx.canvas->restore();
    }
}

} // namespace circle
