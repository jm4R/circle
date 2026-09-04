#include <circle/scroll_bar.hpp>

#include <circle/reactive/bind.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>

#include <SDL3/SDL_events.h>

#include <algorithm>

namespace circle {

scroll_bar::scroll_bar()
{
    implicit_width =
        BIND((orientation, o), (thickness, t), o == vertical ? t : unit{0});
    implicit_height =
        BIND((orientation, o), (thickness, t), o == horizontal ? t : unit{0});

    redraw_on(orientation, policy, position, size, minimum_size,
              active, interactive, pressed, thickness);
    bar_color.value_changed() += [this] { invalidate(); redraw(); };
    bar_color_active.value_changed() += [this] { invalidate(); redraw(); };
}

bool scroll_bar::is_mouse_target() const
{
    return interactive && policy != always_off;
}

float scroll_bar::visual_size() const
{
    return std::max(static_cast<float>(*minimum_size),
                    static_cast<float>(*size));
}

float scroll_bar::visual_position() const
{
    const float raw_size = static_cast<float>(*size);
    if (raw_size >= 1.0f)
        return 0.0f;
    const float vs = visual_size();
    const float raw_pos = static_cast<float>(*position);
    // Map position [0, 1-raw_size] to visual [0, 1-vs]
    const float scale = (1.0f - vs) / (1.0f - raw_size);
    return std::clamp(raw_pos * scale, 0.0f, 1.0f - vs);
}

void scroll_bar::on_event(const event& ev)
{
    if (ev.type != event_type::sdl || !interactive || policy == always_off)
        return;

    const bool is_vertical = (*orientation == vertical);

    if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    {
        const float mx = ev.sdl->button.x;
        const float my = ev.sdl->button.y;

        if (!contains_point(mx, my))
            return;

        const float rx = render_x();
        const float ry = render_y();
        const float track = is_vertical ? static_cast<float>(*height)
                                        : static_cast<float>(*width);
        const float vs = visual_size();
        const float vp = visual_position();
        const float thumb_start = vp * track;
        const float thumb_len = vs * track;
        const float local = is_vertical ? (my - ry) : (mx - rx);

        if (local >= thumb_start && local <= thumb_start + thumb_len)
        {
            drag_offset_ = local - thumb_start;
        }
        else
        {
            drag_offset_ = thumb_len * 0.5f;
            update_position_from_thumb(local, track);
        }
        pressed = true;
        active = true;
    }
    else if (ev.sdl->type == SDL_EVENT_MOUSE_MOTION && pressed)
    {
        const float rx = render_x();
        const float ry = render_y();
        const float track = is_vertical ? static_cast<float>(*height)
                                        : static_cast<float>(*width);
        const float local = is_vertical
                                ? (ev.sdl->motion.y - ry)
                                : (ev.sdl->motion.x - rx);
        update_position_from_thumb(local, track);
    }
    else if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        pressed = false;
        active = false;
    }
}

void scroll_bar::update_position_from_thumb(float local, float track)
{
    const float vs = visual_size();
    const float thumb_len = vs * track;
    const float available = track - thumb_len;
    if (available <= 0.0f)
        return;
    const float normalized = (local - drag_offset_) / available;
    const float raw_size = static_cast<float>(*size);
    if (raw_size < 1.0f)
    {
        const float max_pos = 1.0f - raw_size;
        position = std::clamp(normalized * max_pos, 0.0f, max_pos);
    }
}

void scroll_bar::draw(gfx::context ctx)
{
    const bool should_show =
        (*policy == always_on) ||
        (*policy == as_needed && *size > 0.0f && *size < 1.0f);

    if (!should_show)
        return;

    const bool is_vertical = (*orientation == vertical);
    const float rx = render_x();
    const float ry = render_y();
    const float w = static_cast<float>(*width);
    const float h = static_cast<float>(*height);
    const float track = is_vertical ? h : w;
    const float vs = visual_size();
    const float vp = visual_position();
    const float thumb_len = vs * track;
    const float thumb_start = vp * track;
    const float th = static_cast<float>(*thickness);
    const float r = th / 2.0f;

    SkRect thumb_rect;
    if (is_vertical)
    {
        const float lx = rx + w - th;
        thumb_rect = SkRect::MakeXYWH(lx, ry + thumb_start, th, thumb_len);
    }
    else
    {
        const float ly = ry + h - th;
        thumb_rect = SkRect::MakeXYWH(rx + thumb_start, ly, thumb_len, th);
    }

    SkPaint paint;
    const auto c = (*pressed || *active) ? *bar_color_active : *bar_color;
    paint.setColor(SkColorSetARGB(c.a, c.r, c.g, c.b));
    paint.setAntiAlias(true);

    SkRRect rrect;
    rrect.setRectXY(thumb_rect, r, r);
    ctx.canvas->drawRRect(rrect, paint);
}

} // namespace circle
