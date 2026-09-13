#include <circle/controls/scroll_indicator.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

scroll_indicator::scroll_indicator()
{
    cursor = "default";

    orientation.value_changed() += [this] {
        update_metrics();
        update_implicit_size();
        redraw();
    };
    auto metrics_changed = [this] {
        update_metrics();
        redraw();
    };
    position.value_changed() += metrics_changed;
    size.value_changed() += metrics_changed;
    minimum_size.value_changed() += metrics_changed;
    active.value_changed() += [this] { redraw(); };

    update_metrics();
    update_implicit_size();
}

void scroll_indicator::update_metrics()
{
    const bool is_horizontal =
        *orientation == orientation_t::horizontal;
    horizontal_ = is_horizontal;
    vertical_ = !is_horizontal;

    const float raw_size = std::clamp(*size, 0.0f, 1.0f);
    const float min_size = std::clamp(*minimum_size, 0.0f, 1.0f);
    const float effective_size = std::max(raw_size, min_size);
    visual_size_ = effective_size;

    if (raw_size >= 1.0f)
    {
        visual_position_ = 0.0f;
        return;
    }

    const float raw_position =
        std::clamp(*position, 0.0f, 1.0f - raw_size);
    const float scale =
        (1.0f - effective_size) / (1.0f - raw_size);
    visual_position_ = std::clamp(raw_position * scale, 0.0f,
                                  1.0f - effective_size);
}

void scroll_indicator::update_implicit_size()
{
    const unit thickness = resolved_theme().slider_track_thickness;
    if (*orientation == orientation_t::vertical)
    {
        implicit_width = thickness;
        implicit_height = 0;
    }
    else
    {
        implicit_width = 0;
        implicit_height = thickness;
    }
}

void scroll_indicator::draw(gfx::context ctx)
{
    const float extent = *visual_size;
    if (extent <= 0.0f || extent >= 1.0f)
        return;

    const auto palette = resolved_theme();
    color ink = effectively_enabled() ? palette.foreground_muted
                                      : palette.foreground_disabled;
    ink.a = *active ? 0xe0 : 0x80;

    const float offset = *visual_position;
    const float thickness = palette.slider_track_thickness;
    if (*orientation == orientation_t::vertical)
    {
        const float width = std::min<float>(*this->width, thickness);
        const float height = extent * *this->height;
        detail::fill_rounded_rect(ctx, *this->width - width,
                                  offset * *this->height, width, height,
                                  width * 0.5f, ink);
    }
    else
    {
        const float height = std::min<float>(*this->height, thickness);
        const float width = extent * *this->width;
        detail::fill_rounded_rect(ctx, offset * *this->width,
                                  *this->height - height, width, height,
                                  height * 0.5f, ink);
    }
}

} // namespace circle
