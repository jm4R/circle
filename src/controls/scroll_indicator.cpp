#include <circle/controls/scroll_indicator.hpp>
#include <circle/flickable.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>
#include <stdexcept>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

scroll_indicator_attached::scroll_indicator_attached(item& owner)
{
    auto* content = dynamic_cast<flickable*>(&owner);
    if (!content)
    {
        throw std::invalid_argument("ScrollIndicator attaches to a Flickable");
    }
    owner_ = item::tracking_from(content);
    horizontal.value_changed() +=
        [this] { attach(horizontal_, *horizontal, true); };
    vertical.value_changed() += [this] { attach(vertical_, *vertical, false); };
    x_changed_ =
        content->content_x.value_changed().connect([this] { moved(true); });
    y_changed_ =
        content->content_y.value_changed().connect([this] { moved(false); });
    movement_ended_ = content->movement_ended.connect([this] {
        if (horizontal_)
        {
            horizontal_->active = false;
        }
        if (vertical_)
        {
            vertical_->active = false;
        }
    });
}

scroll_indicator_attached::~scroll_indicator_attached()
{
    attach(horizontal_, {}, true);
    attach(vertical_, {}, false);
}

void scroll_indicator_attached::attach(tracking_ptr<scroll_indicator>& previous,
                                       tracking_ptr<scroll_indicator> next,
                                       bool horizontal)
{
    if (previous)
    {
        previous->size.detach();
        previous->position.detach();
        previous->active = false;
        if (previous->parent() == owner_)
        {
            previous->x.detach();
            previous->y.detach();
            previous->width.detach();
            previous->height.detach();
        }
    }
    previous = next;
    if (!next || !owner_)
    {
        return;
    }
    auto& content = *owner_;
    next->orientation = horizontal ? scroll_indicator::orientation_t::horizontal
                                   : scroll_indicator::orientation_t::vertical;
    if (!next->parent())
    {
        content.add(item::tracking_from(next.get()));
    }
    if (horizontal)
    {
        next->size =
            BIND((content.width, viewport), (content.content_width, extent),
                 extent > 0 ? std::min(1.f, viewport / extent) : 1.f);
        next->position =
            BIND((content.content_x, offset), (content.content_width, extent),
                 extent > 0 ? offset / extent : 0.f);
        if (next->parent() == owner_)
        {
            next->width = BIND_EQ(content.width);
            next->x = BIND_EQ(content.content_x);
            next->y =
                BIND((content.content_y, offset), (content.height, height),
                     (next->height, thickness), offset + height - thickness);
        }
    }
    else
    {
        next->size =
            BIND((content.height, viewport), (content.content_height, extent),
                 extent > 0 ? std::min(1.f, viewport / extent) : 1.f);
        next->position =
            BIND((content.content_y, offset), (content.content_height, extent),
                 extent > 0 ? offset / extent : 0.f);
        if (next->parent() == owner_)
        {
            next->height = BIND_EQ(content.height);
            next->y = BIND_EQ(content.content_y);
            next->x =
                BIND((content.content_x, offset), (content.width, width),
                     (next->width, thickness), offset + width - thickness);
        }
    }
}

void scroll_indicator_attached::moved(bool horizontal)
{
    auto next = horizontal ? horizontal_ : vertical_;
    if (!next || !owner_)
    {
        return;
    }
    next->active = true;
    auto* runtime = owner_->scene() ? &owner_->scene()->runtime_service()
                                    : runtime::current();
    if (!runtime)
    {
        return;
    }
    if (!activity_timer_)
    {
        activity_timer_ = make_ptr<timer>(*runtime);
        activity_timer_->interval = 200;
        activity_timer_->triggered += [this] {
            if (owner_ && owner_->moving)
            {
                return;
            }
            if (horizontal_)
            {
                horizontal_->active = false;
            }
            if (vertical_)
            {
                vertical_->active = false;
            }
        };
    }
    activity_timer_->restart();
}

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
    const bool is_horizontal = *orientation == orientation_t::horizontal;
    horizontal.set(is_horizontal);
    vertical.set(!is_horizontal);

    const float raw_size = std::clamp(*size, 0.0f, 1.0f);
    const float min_size = std::clamp(*minimum_size, 0.0f, 1.0f);
    float visual_offset = *position;
    if (min_size > raw_size)
    {
        visual_offset *= (1.0f - min_size) / (1.0f - raw_size);
    }

    const float preferred_size = std::max(raw_size, min_size);
    // Preserve overshoot until the portion outside the track is deducted.
    const float effective_size = std::max(
        min_size, std::min(preferred_size + std::min(0.0f, visual_offset),
                           1.0f - visual_offset));
    visual_size.set(effective_size);
    visual_position.set(std::clamp(visual_offset, 0.0f, 1.0f - effective_size));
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
    {
        return;
    }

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
