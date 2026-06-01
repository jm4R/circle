#include <circle/list_view.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkRect.h>

#include <SDL3/SDL_events.h>

#include <algorithm>

namespace circle {

list_view_base::list_view_base()
{
    clip = true;

    auto on_change = [this] {
        update_visible();
        redraw();
    };
    content_y.value_changed().connect(on_change);
    height.value_changed().connect(on_change);
    width.value_changed().connect(on_change);
    row_height.value_changed().connect(on_change);
}

bool list_view_base::is_mouse_target() const
{
    return true;
}

void list_view_base::render(gfx::context& ctx)
{
    if (!visible)
        return;

    draw(ctx);
    cleanup_children();

    ctx.canvas->save();
    ctx.canvas->clipRect(
        SkRect::MakeXYWH(render_x(), render_y(), width, height));

    for (auto& child : children())
    {
        if (child && child->visible)
            child->render(ctx);
    }

    ctx.canvas->restore();
}

void list_view_base::on_event(const event& ev)
{
    if (ev.type != event_type::sdl)
        return;

    if (ev.sdl->type == SDL_EVENT_MOUSE_WHEEL)
    {
        constexpr float scroll_speed = 40.0f;
        content_y = *content_y - static_cast<unit>(ev.sdl->wheel.y *
                                                   scroll_speed);
        clamp_scroll();
    }
}

void list_view_base::clamp_scroll()
{
    const unit max_scroll =
        std::max(*count * *row_height - *height, unit{0});
    content_y = std::clamp(*content_y, unit{0}, max_scroll);
}

} // namespace circle
