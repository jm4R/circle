#include <circle/flickable.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkRect.h>

#include <SDL3/SDL_events.h>

#include <algorithm>

namespace circle {

flickable::flickable()
{
    clip = true;

    auto clamp = [this] { clamp_content_position(); };
    content_width.value_changed().connect(clamp);
    content_height.value_changed().connect(clamp);
    width.value_changed().connect(clamp);
    height.value_changed().connect(clamp);

    redraw_on(content_x, content_y, content_width, content_height);
}

void flickable::render_content(gfx::context item_ctx)
{
    ensure_polished();
    draw(item_ctx);

    item_ctx.canvas->save();
    item_ctx.canvas->clipRect(SkRect::MakeXYWH(0, 0, width, height));
    item_ctx.canvas->translate(-static_cast<float>(*content_x),
                               -static_cast<float>(*content_y));

    for (auto& child : children())
    {
        child->render(item_ctx);
    }

    item_ctx.canvas->restore();
}

bool flickable::is_mouse_target() const
{
    return true;
}

void flickable::on_event(const event& ev)
{
    if (ev.type != event_type::sdl)
    {
        return;
    }

    switch (ev.sdl->type)
    {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ev.sdl->button.button == SDL_BUTTON_LEFT)
        {
            dragging_ = true;
            drag_last_x_ = ev.sdl->button.x;
            drag_last_y_ = ev.sdl->button.y;
        }
        break;

    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ev.sdl->button.button == SDL_BUTTON_LEFT)
        {
            dragging_ = false;
        }
        break;

    case SDL_EVENT_MOUSE_MOTION:
        if (dragging_)
        {
            const float dx = ev.sdl->motion.x - drag_last_x_;
            const float dy = ev.sdl->motion.y - drag_last_y_;

            content_x = *content_x - static_cast<unit>(dx);
            content_y = *content_y - static_cast<unit>(dy);
            clamp_content_position();

            drag_last_x_ = ev.sdl->motion.x;
            drag_last_y_ = ev.sdl->motion.y;
        }
        break;

    case SDL_EVENT_MOUSE_WHEEL:
    {
        constexpr float scroll_speed = 40.0f;
        float dx = ev.sdl->wheel.x * scroll_speed;
        float dy = ev.sdl->wheel.y * scroll_speed;

        // A plain wheel only reports the vertical axis, so drive the
        // horizontal one with it when that is the only axis that can scroll.
        if (dx == 0.0f && can_scroll_horizontally() && !can_scroll_vertically())
        {
            dx = dy;
            dy = 0.0f;
        }

        content_x = *content_x - dx;
        content_y = *content_y - dy;
        clamp_content_position();
        break;
    }
    }
}

void flickable::draw(gfx::context ctx)
{
    // flickable itself is transparent — children are offset
}

std::pair<float, float> flickable::to_children_space(float local_x,
                                                     float local_y) const
{
    return {local_x + static_cast<float>(*content_x),
            local_y + static_cast<float>(*content_y)};
}

std::pair<float, float> flickable::from_children_space(float child_x,
                                                       float child_y) const
{
    return {child_x - static_cast<float>(*content_x),
            child_y - static_cast<float>(*content_y)};
}

bool flickable::can_scroll_horizontally() const
{
    return *content_width > *width;
}

bool flickable::can_scroll_vertically() const
{
    return *content_height > *height;
}

void flickable::clamp_content_position()
{
    const unit max_x = std::max(unit(0), *content_width - *width);
    const unit max_y = std::max(unit(0), *content_height - *height);
    content_x = std::clamp(*content_x, unit(0), max_x);
    content_y = std::clamp(*content_y, unit(0), max_y);
}

} // namespace circle
