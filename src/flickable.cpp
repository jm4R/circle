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

void flickable::render(gfx::context& ctx)
{
    if (!visible)
        return;

    draw(ctx);

    ctx.canvas->save();
    ctx.canvas->clipRect(
        SkRect::MakeXYWH(render_x(), render_y(), width, height));
    ctx.canvas->translate(-static_cast<float>(*content_x),
                          -static_cast<float>(*content_y));

    for (auto& child : children())
    {
        child->render(ctx);
    }

    ctx.canvas->restore();
}

bool flickable::is_mouse_target() const
{
    return true;
}

void flickable::on_event(const event& ev)
{
    if (ev.type != event_type::sdl)
        return;

    if (ev.sdl->type == SDL_EVENT_MOUSE_WHEEL)
    {
        constexpr float scroll_speed = 40.0f;
        const float dx = ev.sdl->wheel.x * scroll_speed;
        const float dy = ev.sdl->wheel.y * scroll_speed;

        content_x = *content_x - dx;
        content_y = *content_y - dy;
        clamp_content_position();
    }
}

void flickable::draw(gfx::context ctx)
{
    // flickable itself is transparent — children are offset
}

void flickable::clamp_content_position()
{
    const unit max_x = std::max(unit(0), *content_width - *width);
    const unit max_y = std::max(unit(0), *content_height - *height);
    content_x = std::clamp(*content_x, unit(0), max_x);
    content_y = std::clamp(*content_y, unit(0), max_y);
}

} // namespace circle
