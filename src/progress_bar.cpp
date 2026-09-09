#include <circle/progress_bar.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

progress_bar::progress_bar()
{
    auto range_changed = [this] {
        clamp_value();
        redraw();
    };
    from.value_changed() += range_changed;
    to.value_changed() += range_changed;
    value.value_changed() += range_changed;
    update_implicit_size();
}

void progress_bar::clamp_value()
{
    if (clamping_)
        return;
    const auto low = std::min(*from, *to);
    const auto high = std::max(*from, *to);
    const auto limited = std::clamp(*value, low, high);
    if (limited != *value)
    {
        clamping_ = true;
        value = limited;
        clamping_ = false;
    }
}

float progress_bar::position() const
{
    const float span = static_cast<float>(*to - *from);
    if (span == 0)
        return 0;
    return std::clamp(static_cast<float>((*value - *from) / span), 0.0f, 1.0f);
}

void progress_bar::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = 160;
    implicit_height = palette.slider_track_thickness;
}

void progress_bar::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const float h = std::min<float>(*height, palette.slider_track_thickness);
    const float y = (*height - h) * 0.5f;
    detail::fill_rounded_rect(ctx, 0, y, *width, h, h * 0.5f,
                              palette.border);
    detail::fill_rounded_rect(ctx, 0, y, *width * position(), h, h * 0.5f,
                              palette.accent);
}

} // namespace circle
