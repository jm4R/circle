#include <circle/flickable.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkRect.h>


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

    if (has_negative_z_children())
    {
        item_ctx.canvas->save();
        item_ctx.canvas->clipRect(SkRect::MakeXYWH(0, 0, width, height));
        item_ctx.canvas->translate(-static_cast<float>(*content_x),
                                   -static_cast<float>(*content_y));
        render_children(item_ctx, true);
        item_ctx.canvas->restore();
    }

    draw(item_ctx);

    item_ctx.canvas->save();
    item_ctx.canvas->clipRect(SkRect::MakeXYWH(0, 0, width, height));
    item_ctx.canvas->translate(-static_cast<float>(*content_x),
                               -static_cast<float>(*content_y));
    render_children(item_ctx, false);
    item_ctx.canvas->restore();
}

bool flickable::is_mouse_target() const
{
    return true;
}

void flickable::on_event(event& ev)
{
    if (ev.type == event_type::pointer)
    {
        const auto local =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y);
        switch (ev.pointer.type)
        {
        case pointer_event_type::press:
            if (ev.pointer.button == mouse_button::left)
            {
                dragging_ = true;
                drag_last_x_ = local.first;
                drag_last_y_ = local.second;
                ev.pointer.accepted = true;
            }
            break;

        case pointer_event_type::release:
        case pointer_event_type::cancel:
            if (ev.pointer.button == mouse_button::left ||
                ev.pointer.type == pointer_event_type::cancel)
            {
                dragging_ = false;
            }
            break;

        case pointer_event_type::move:
            if (dragging_)
            {
                const float dx = local.first - drag_last_x_;
                const float dy = local.second - drag_last_y_;

                content_x = *content_x - static_cast<unit>(dx);
                content_y = *content_y - static_cast<unit>(dy);
                clamp_content_position();

                drag_last_x_ = local.first;
                drag_last_y_ = local.second;
            }
            break;
        }
        return;
    }

    if (ev.type != event_type::wheel)
        return;

    constexpr float scroll_speed = 40.0f;
    float scene_dx = ev.wheel.pixel_delta.x;
    float scene_dy = ev.wheel.pixel_delta.y;
    if (scene_dx == 0.0f && scene_dy == 0.0f)
    {
        scene_dx = ev.wheel.angle_delta.x * scroll_speed;
        scene_dy = ev.wheel.angle_delta.y * scroll_speed;
    }

    const auto local_origin =
        map_to_local(ev.wheel.position.x, ev.wheel.position.y);
    const auto local_delta_end =
        map_to_local(ev.wheel.position.x + scene_dx,
                     ev.wheel.position.y + scene_dy);
    float dx = local_delta_end.first - local_origin.first;
    float dy = local_delta_end.second - local_origin.second;

    // A plain wheel only reports the vertical axis, so drive the horizontal
    // one with it when that is the only axis that can scroll.
    if (dx == 0.0f && can_scroll_horizontally() && !can_scroll_vertically())
    {
        dx = dy;
        dy = 0.0f;
    }

    const auto old_x = *content_x;
    const auto old_y = *content_y;
    content_x = old_x - dx;
    content_y = old_y - dy;
    clamp_content_position();
    ev.wheel.accepted = *content_x != old_x || *content_y != old_y;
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
