#include <circle/shape.hpp>
#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPath.h>
#include <include/core/SkPathBuilder.h>
#include <include/core/SkRect.h>
#include <include/core/SkShader.h>
#include <include/effects/SkDashPathEffect.h>
#include <include/effects/SkGradient.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <variant>
#include <vector>

namespace circle {

namespace {

SkPaint::Cap to_skia(shape_path::cap_style_t style)
{
    switch (style)
    {
    case shape_path::flat_cap:
        return SkPaint::kButt_Cap;
    case shape_path::round_cap:
        return SkPaint::kRound_Cap;
    case shape_path::square_cap:
        return SkPaint::kSquare_Cap;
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
        return SkPaint::kBevel_Join;
    }
    return SkPaint::kBevel_Join;
}

void append(SkPathBuilder& builder, const path_line& line)
{
    const auto current = builder.getLastPt().value_or(SkPoint{0, 0});
    const auto x = line.relative_x ? current.x() + *line.relative_x : line.x;
    const auto y = line.relative_y ? current.y() + *line.relative_y : line.y;
    builder.lineTo(x, y);
}

void append_arc_part(SkPathBuilder& builder, const SkRect& oval, float start,
                     float sweep, bool move_to_start)
{
    builder.arcTo(oval, start, sweep, move_to_start);
}

bool is_finite(const path_angle_arc& arc)
{
    return std::isfinite(arc.center_x) && std::isfinite(arc.center_y) &&
           std::isfinite(arc.radius_x) && std::isfinite(arc.radius_y) &&
           std::isfinite(arc.start_angle) && std::isfinite(arc.sweep_angle);
}

void append(SkPathBuilder& builder, const path_angle_arc& arc)
{
    // Like QPainterPath::arcTo: non-finite arcs are ignored and sweeps beyond
    // a full turn draw one full turn.
    if (!is_finite(arc))
    {
        return;
    }
    const auto radius_x = std::abs(arc.radius_x);
    const auto radius_y = std::abs(arc.radius_y);
    const auto oval =
        SkRect::MakeLTRB(arc.center_x - radius_x, arc.center_y - radius_y,
                         arc.center_x + radius_x, arc.center_y + radius_y);

    auto remaining =
        std::clamp(static_cast<float>(arc.sweep_angle), -360.f, 360.f);
    auto start = static_cast<float>(arc.start_angle);
    auto move_to_start = arc.move_to_start;

    // Skia treats a 360 degree arc as coincident start/end vectors in arcTo().
    // Splitting long sweeps also preserves the requested direction.
    while (std::abs(remaining) > 180.f)
    {
        const auto part = std::copysign(180.f, remaining);
        append_arc_part(builder, oval, start, part, move_to_start);
        start += part;
        remaining -= part;
        move_to_start = false;
    }
    append_arc_part(builder, oval, start, remaining, move_to_start);
}

SkPath build_path(const shape_path& model)
{
    SkPathBuilder builder;
    builder.setFillType(model.fill_rule == shape_path::odd_even_fill
                            ? SkPathFillType::kEvenOdd
                            : SkPathFillType::kWinding);
    builder.moveTo(model.start_x, model.start_y);

    for (const auto& element : model.elements())
    {
        std::visit([&](const auto& value) { append(builder, value); }, element);
    }
    return builder.detach();
}

sk_sp<SkShader> build_fill_gradient(const circle::gradient& gradient,
                                    const SkRect& bounds)
{
    const auto& stops = gradient.stops();
    if (gradient.orientation() == circle::gradient::none || stops.size() < 2)
    {
        return nullptr;
    }

    std::vector<SkColor4f> colors;
    std::vector<float> positions;
    colors.reserve(stops.size());
    positions.reserve(stops.size());
    for (const auto& stop : stops)
    {
        const auto color = stop.color;
        colors.emplace_back(color.r / 255.f, color.g / 255.f, color.b / 255.f,
                            color.a / 255.f);
        positions.emplace_back(stop.position);
    }

    const auto start = SkPoint{bounds.left(), bounds.top()};
    const auto end = gradient.orientation() == circle::gradient::horizontal
                         ? SkPoint{bounds.right(), bounds.top()}
                         : SkPoint{bounds.left(), bounds.bottom()};
    const std::array points{start, end};
    SkGradient::Colors gradient_colors(
        SkSpan(colors.data(), colors.size()),
        SkSpan(positions.data(), positions.size()), SkTileMode::kClamp);
    return SkShaders::LinearGradient(
        points.data(), SkGradient{gradient_colors, {}});
}

// Qt Quick Shapes stroke nothing for a path whose points all coincide, while
// Skia would draw its caps.
bool has_length(const SkPath& path)
{
    const auto bounds = path.getBounds();
    return bounds.width() > 0 || bounds.height() > 0;
}

bool valid_dash_pattern(const std::vector<unit>& pattern)
{
    return pattern.size() >= 2 && pattern.size() % 2 == 0 &&
           std::all_of(pattern.begin(), pattern.end(),
                       [](unit value) { return value > 0; });
}

} // namespace

struct shape_impl
{
    std::vector<SkPath> paths;
    std::vector<sk_sp<SkShader>> fill_gradients;
    rect bounds;
};

shape::shape() : impl_{std::make_unique<shape_impl>()}
{
    paths.value_changed() += [this] {
        rebuild_paths();
        redraw();
    };
    antialiasing.value_changed() += [this] { redraw(); };
    rebuild_paths();
}

shape::~shape() = default;

rect shape::bounding_rect() const
{
    return impl_->bounds;
}

void shape::rebuild_paths()
{
    impl_->paths.clear();
    impl_->paths.reserve(paths->size());
    impl_->fill_gradients.clear();
    impl_->fill_gradients.reserve(paths->size());

    SkRect bounds = SkRect::MakeEmpty();
    bool has_bounds = false;
    for (const auto& model : *paths)
    {
        auto path = build_path(model);
        const auto path_bounds = path.computeTightBounds();
        impl_->fill_gradients.emplace_back(
            build_fill_gradient(model.fill_gradient, path_bounds));
        if (!path.isEmpty())
        {
            if (has_bounds)
            {
                bounds.join(path_bounds);
            }
            else
            {
                bounds = path_bounds;
                has_bounds = true;
            }
        }
        impl_->paths.emplace_back(std::move(path));
    }

    impl_->bounds = has_bounds
                        ? rect{bounds.x(), bounds.y(), bounds.width(),
                               bounds.height()}
                        : rect{};
    implicit_width = has_bounds ? std::max(0.f, bounds.right()) : 0.f;
    implicit_height = has_bounds ? std::max(0.f, bounds.bottom()) : 0.f;
}

void shape::draw(gfx::context ctx)
{
    const auto count = std::min(impl_->paths.size(), paths->size());
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto& model = (*paths)[i];
        const auto& path = impl_->paths[i];

        if (model.fill_gradient.orientation() != circle::gradient::none)
        {
            if (const auto& shader = impl_->fill_gradients[i])
            {
                SkPaint paint;
                paint.setAntiAlias(antialiasing);
                paint.setStyle(SkPaint::kFill_Style);
                paint.setShader(shader);
                paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
                ctx.canvas->drawPath(path, paint);
            }
        }
        else if (!model.fill_color.is_transparent())
        {
            SkPaint paint;
            paint.setAntiAlias(antialiasing);
            paint.setStyle(SkPaint::kFill_Style);
            paint.setARGB(gfx::apply_opacity(model.fill_color.a, ctx.opacity),
                          model.fill_color.r, model.fill_color.g,
                          model.fill_color.b);
            ctx.canvas->drawPath(path, paint);
        }

        if (!model.stroke_color.is_transparent() && model.stroke_width >= 0 &&
            has_length(path))
        {
            SkPaint paint;
            paint.setAntiAlias(antialiasing);
            paint.setStyle(SkPaint::kStroke_Style);
            paint.setStrokeWidth(model.stroke_width);
            paint.setStrokeCap(to_skia(model.cap_style));
            paint.setStrokeJoin(to_skia(model.join_style));
            paint.setStrokeMiter(model.miter_limit);
            paint.setARGB(gfx::apply_opacity(model.stroke_color.a, ctx.opacity),
                          model.stroke_color.r, model.stroke_color.g,
                          model.stroke_color.b);

            if (model.stroke_style == shape_path::dash_line &&
                model.stroke_width > 0 &&
                valid_dash_pattern(model.dash_pattern))
            {
                std::vector<SkScalar> intervals;
                intervals.reserve(model.dash_pattern.size());
                for (const auto value : model.dash_pattern)
                {
                    intervals.push_back(value * model.stroke_width);
                }
                paint.setPathEffect(SkDashPathEffect::Make(
                    SkSpan<const SkScalar>{intervals},
                    model.dash_offset * model.stroke_width));
            }
            ctx.canvas->drawPath(path, paint);
        }
    }
}

} // namespace circle
