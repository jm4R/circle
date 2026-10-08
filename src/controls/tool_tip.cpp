#include <circle/controls/tool_tip.hpp>

#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

tool_tip::tool_tip()
{
    take_focus = false;
    close_on_escape = false;
    close_on_press_outside = false;
    cursor = "default";
    text.value_changed().connect([this] {
        update_implicit_size();
        redraw();
    });
    update_implicit_size();
}

tool_tip::~tool_tip() = default;

void tool_tip::show(std::string value, int duration)
{
    text = std::move(value);
    timeout = duration;
    pending_x_ = *x;
    pending_y_ = *y;
    ensure_timers();
    if (show_timer_)
        show_timer_->stop();
    if (hide_timer_)
        hide_timer_->stop();
    show_pending();
}

void tool_tip::show_at(std::string value, float window_x, float window_y)
{
    text = std::move(value);
    pending_x_ = window_x;
    pending_y_ = window_y;
    ensure_timers();
    if (show_timer_)
        show_timer_->stop();
    if (hide_timer_)
        hide_timer_->stop();
    if (show_timer_ && *delay > 0)
    {
        show_timer_->interval = *delay;
        show_timer_->start();
    }
    else
    {
        show_pending();
    }
}

void tool_tip::show_below(std::string value, const item& anchor, unit gap)
{
    const auto point = anchor.map_to_scene(0, *anchor.height + gap);
    show_at(std::move(value), point.first, point.second);
}

void tool_tip::hide()
{
    if (show_timer_)
        show_timer_->stop();
    if (hide_timer_)
        hide_timer_->stop();
    close();
}

void tool_tip::ensure_timers()
{
    auto* owner_scene = scene();
    if (!owner_scene || show_timer_)
        return;
    show_timer_ = make_ptr<timer>(owner_scene->runtime_service());
    hide_timer_ = make_ptr<timer>(owner_scene->runtime_service());
    show_timer_->triggered.connect([this] { show_pending(); });
    hide_timer_->triggered.connect([this] { close(); });
}

void tool_tip::show_pending()
{
    popup::open_at(pending_x_, pending_y_);
    if (hide_timer_ && *timeout > 0)
    {
        hide_timer_->interval = *timeout;
        hide_timer_->start();
    }
}

void tool_tip::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = std::max(
        unit{32}, detail::text_width_hint(*text, palette.control_font_size) +
                      palette.horizontal_padding * 2);
    implicit_height = palette.small_control_height + 4;
}

void tool_tip::draw(gfx::context ctx)
{
    popup::draw(ctx);
    const auto palette = resolved_theme();
    detail::draw_centered_text(ctx, *text, palette.foreground,
                               palette.control_font_size, 0, 0, *width,
                               *height);
}

} // namespace circle
