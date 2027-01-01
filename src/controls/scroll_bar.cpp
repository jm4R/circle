#include "private/accessible_value.hpp"
#include <circle/accessibility.hpp>
#include <circle/controls/scroll_bar.hpp>

#include <circle/reactive/bind.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>

#include <algorithm>
#include <cmath>

namespace circle {

scroll_bar::scroll_bar()
{
    cursor_shape = circle::cursor_shape::pointing_hand_cursor;
    update_implicit_size();

    redraw_on(orientation, policy, position, size, minimum_size, active,
              interactive, thickness, padding);

    hovered.value_changed() += [this] { update_active(); };
    pressed.value_changed() += [this] { update_active(); };

    // QQuickScrollBar::setSize: the size stays within [0, 1] and a larger
    // thumb pulls the position back so that it still ends at 1.
    size.value_changed() += [this] {
        if (std::isnan(*size))
        {
            return;
        }
        const float bounded = std::clamp(*size, 0.0f, 1.0f);
        if (bounded != *size)
        {
            size.set_current_value(bounded);
            return;
        }
        if (*size + *position > 1.0f)
        {
            position.set_current_value(1.0f - *size);
        }
    };
}

void scroll_bar::update_active()
{
    active.set_current_value(content_moving_ ||
                             (*interactive && (*pressed || *hovered)));
}

void scroll_bar::set_content_moving(bool value)
{
    content_moving_ = value;
    update_active();
}

void scroll_bar::update_implicit_size()
{
    implicit_width =
        BIND((orientation, o), (thickness, t), (padding, p),
             o == circle::orientation::vertical ? t + 2 * p : unit{0});
    implicit_height =
        BIND((orientation, o), (thickness, t), (padding, p),
             o == circle::orientation::horizontal ? t + 2 * p : unit{0});
}

bool scroll_bar::is_mouse_target() const
{
    return interactive && shown() && control::is_mouse_target();
}

bool scroll_bar::shown() const
{
    return *policy == always_on ||
           (*policy == as_needed && *size > 0.0f && *size < 1.0f);
}

float scroll_bar::track_length() const
{
    const unit length =
        *orientation == circle::orientation::vertical ? *height : *width;
    return std::max(0.0f, static_cast<float>(length - 2 * *padding));
}

float scroll_bar::visual_size() const
{
    const float logical = std::clamp(*size, 0.0f, 1.0f);
    const float minimum = std::clamp(*minimum_size, 0.0f, 1.0f);
    return std::max(logical, minimum);
}

float scroll_bar::visual_position() const
{
    const float raw_size = std::clamp(*size, 0.0f, 1.0f);
    if (raw_size >= 1.0f)
    {
        return 0.0f;
    }
    const float vs = visual_size();
    const float raw_pos = std::clamp(*position, 0.0f, 1.0f - raw_size);
    // Map position [0, 1-raw_size] to visual [0, 1-vs]
    const float scale = (1.0f - vs) / (1.0f - raw_size);
    return std::clamp(raw_pos * scale, 0.0f, 1.0f - vs);
}

void scroll_bar::on_event(event& ev)
{
    if (ev.type != event_type::pointer)
    {
        return;
    }

    const bool touch = ev.pointer.device == pointer_device_type::touch;
    const auto can_interact = [this] {
        return *enabled && interactive && policy != always_off;
    };
    const auto local_position = [this, &ev] {
        const auto [x, y] =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y);
        return (*orientation == circle::orientation::vertical ? y : x) -
               *padding;
    };
    if (touch && ev.pointer.type == pointer_event_type::release &&
        ev.pointer.button == mouse_button::left && pressed && can_interact())
    {
        auto self = tracking_from(this);
        const float track = track_length();
        const float local = local_position();
        if (local >= 0 && local < track)
        {
            update_position_from_thumb(local, track);
        }
        if (!self)
        {
            return;
        }
    }

    control::on_event(ev);
    if (!can_interact())
    {
        return;
    }

    if (ev.pointer.type == pointer_event_type::press &&
        ev.pointer.button == mouse_button::left)
    {
        const float mx = ev.pointer.position.x;
        const float my = ev.pointer.position.y;

        if (!contains_point(mx, my))
        {
            return;
        }

        const float track = track_length();
        const float vs = visual_size();
        const float vp = visual_position();
        const float thumb_start = vp * track;
        const float thumb_len = vs * track;
        const float local = local_position();

        if (local >= thumb_start && local <= thumb_start + thumb_len)
        {
            drag_offset_ = local - thumb_start;
        }
        else
        {
            drag_offset_ = thumb_len * 0.5f;
            if (!touch)
            {
                update_position_from_thumb(local, track);
            }
        }
        pressed_ = true;
    }
    else if (ev.pointer.type == pointer_event_type::move && pressed)
    {
        update_position_from_thumb(local_position(), track_length());
    }
}

void scroll_bar::update_position_from_thumb(float local, float track)
{
    const float vs = visual_size();
    const float thumb_len = vs * track;
    const float available = track - thumb_len;
    if (available <= 0.0f)
    {
        return;
    }
    const float normalized = (local - drag_offset_) / available;
    const float raw_size = std::clamp(*size, 0.0f, 1.0f);
    if (raw_size < 1.0f)
    {
        const float max_pos = 1.0f - raw_size;
        position.set_current_value(
            std::clamp(normalized * max_pos, 0.0f, max_pos));
    }
}

void scroll_bar::draw(gfx::context ctx)
{
    if (!shown())
    {
        return;
    }

    const bool is_vertical = (*orientation == circle::orientation::vertical);
    const float w = static_cast<float>(*width);
    const float h = static_cast<float>(*height);
    const float inset = static_cast<float>(*padding);
    const float track = track_length();
    const float thumb_len = visual_size() * track;
    const float thumb_start = inset + visual_position() * track;
    const float th = static_cast<float>(*thickness);
    const float r = th / 2.0f;

    SkRect thumb_rect;
    if (is_vertical)
    {
        thumb_rect =
            SkRect::MakeXYWH(w - inset - th, thumb_start, th, thumb_len);
    }
    else
    {
        thumb_rect =
            SkRect::MakeXYWH(thumb_start, h - inset - th, thumb_len, th);
    }

    const auto palette = resolved_theme();
    auto c =
        (*pressed || *active) ? palette.foreground : palette.foreground_muted;
    c.a = (*pressed || *active) ? 0xc8 : 0x80;

    SkPaint paint;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    paint.setAntiAlias(true);

    SkRRect rrect;
    rrect.setRectXY(thumb_rect, r, r);
    ctx.canvas->drawRRect(rrect, paint);
}

void scroll_bar::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::scroll_bar;
    description.value = detail::accessible_number(*position);
    description.range = {0, std::max(0.0f, 1 - *size), *position};
}

} // namespace circle
