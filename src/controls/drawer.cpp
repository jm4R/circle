#include <circle/controls/drawer.hpp>

#include <circle/pointer_handler.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace circle {
namespace {

bool horizontal(drawer::edge_t edge)
{
    return edge == drawer::left_edge || edge == drawer::right_edge;
}

bool from_start(drawer::edge_t edge)
{
    return edge == drawer::left_edge || edge == drawer::top_edge;
}

unit inward(drawer::edge_t edge, point value)
{
    const auto axis = horizontal(edge) ? value.x : value.y;
    return from_start(edge) ? axis : -axis;
}

} // namespace

class drawer::swipe_handler : public pointer_handler
{
public:
    swipe_handler(item& overlay, drawer& owner)
        : pointer_handler{overlay}, owner_{owner}
    {
        grab_permissions = can_take_over_from_items;
        grab_changed +=
            [this](grab_transition transition, const handler_point& point) {
                if (transition == grab_transition::grab_exclusive)
                {
                    auto self = tracking_from(this);
                    owner_.begin_swipe();
                    if (self)
                    {
                        owner_.update_swipe(initial_, displacement(point));
                    }
                }
            };
    }

private:
    event_result handle_pointer_event(const event& ev,
                                      const handler_point& point) override
    {
        if (ev.pointer.type == pointer_event_type::press)
        {
            if ((ev.pointer.device != pointer_device_type::touch &&
                 ev.pointer.button != mouse_button::left) ||
                !owner_.can_start_swipe(point.scene_position))
            {
                return event_result::ignore;
            }
            edge_ = *owner_.edge;
            initially_open_ = *owner_.opened;
            initial_ = initially_open_ ? *owner_.position : unit{0};
            return event_result::grab_passive;
        }

        if (!owner_.interactive || !owner_.effectively_enabled() ||
            edge_ != *owner_.edge)
        {
            handle_grab_canceled(point);
            return event_result::release;
        }
        const auto distance = displacement(point);
        if (ev.pointer.type == pointer_event_type::release)
        {
            if (active)
            {
                const auto position = *owner_.position;
                const auto velocity = inward(edge_, point.velocity);
                const bool open =
                    position > .7f || velocity > 300 ||
                    (position >= .3f && velocity >= -300 && distance > 0);
                owner_.end_swipe(open);
            }
            return event_result::release;
        }
        if (active)
        {
            owner_.update_swipe(initial_, distance);
            return event_result::grab_exclusive;
        }

        const auto cross =
            horizontal(edge_)
                ? point.scene_position.y - point.scene_press_position.y
                : point.scene_position.x - point.scene_press_position.x;
        constexpr unit threshold = 20;
        const bool moved_in_direction =
            initially_open_ ? distance < -threshold : distance > threshold;
        if (moved_in_direction && std::abs(cross) <= threshold)
        {
            return owner_.can_start_swipe(point.scene_press_position)
                       ? event_result::grab_exclusive
                       : event_result::release;
        }
        return event_result::grab_passive;
    }

    void handle_grab_canceled(const handler_point&) override
    {
        if (owner_.dragging_)
        {
            owner_.end_swipe(initially_open_);
        }
    }

    unit displacement(const handler_point& point) const
    {
        return inward(edge_,
                      {point.scene_position.x - point.scene_press_position.x,
                       point.scene_position.y - point.scene_press_position.y});
    }

    drawer& owner_;
    edge_t edge_{left_edge};
    unit initial_{};
    bool initially_open_{};
};

drawer::drawer()
{
    modal = true;
    close_policy = close_on_escape | close_on_release_outside;
    drawer::update_implicit_size();
    position_writer_ =
        position.intercept([this](change_request<unit>& request) {
            request.defer();
            if (!std::isnan(request.value()))
            {
                position_writer_.publish(
                    std::clamp(request.value(), unit{0}, unit{1}));
            }
        });
    position.value_changed() += [this] {
        auto self = tracking_from(this);
        constrain_to_window();
        if (self)
        {
            redraw_backdrop();
        }
    };
    animated_position_.value_changed() +=
        [this] { position_writer_.publish(*animated_position_); };
    auto place = [this] { constrain_to_window(); };
    width.value_changed() += place;
    height.value_changed() += place;
    edge.value_changed() += [this] {
        auto self = tracking_from(this);
        update_implicit_size();
        constrain_to_window();
        if (self)
        {
            redraw();
        }
    };
}

drawer::~drawer()
{
    position_writer_.reset();
}

void drawer::on_theme_changed()
{
    if (auto* owner = scene();
        owner && (!swipe_ || swipe_->parent() != owner->overlay()))
    {
        swipe_ = make_ptr<swipe_handler>(*owner->overlay(), *this);
        scene_width_changed_ = owner->width.value_changed().connect(
            [this] { constrain_to_window(); });
        scene_height_changed_ = owner->height.value_changed().connect(
            [this] { constrain_to_window(); });
    }
    popup::on_theme_changed();
    constrain_to_window();
}

void drawer::constrain_to_window()
{
    auto* owner = scene();
    if (!owner)
    {
        return;
    }
    const auto side = *edge;
    const bool along_x = horizontal(side);
    const auto scene_extent = along_x ? *owner->width : *owner->height;
    const auto size = extent();
    const auto coordinate = from_start(side) ? (*position - 1) * size
                                             : scene_extent - *position * size;
    auto self = tracking_from(this);
    if (std::exchange(last_horizontal_, along_x) != along_x)
    {
        (along_x ? y : x) = 0;
    }
    if (self)
    {
        (along_x ? x : y) = coordinate;
    }
}

void drawer::configure_backdrop(item& backdrop, circle::scene& owner)
{
    // Qt Quick limits blocking to the dimmer's band when it exists. Without
    // a dimmer, a modal drawer consumes outside input across the window.
    backdrop.x = BIND((dim, shaded), (edge, side), (x, offset),
                      shaded && !horizontal(side) ? offset : 0);
    backdrop.y = BIND((dim, shaded), (edge, side), (y, offset),
                      shaded && horizontal(side) ? offset : 0);
    backdrop.width =
        BIND((dim, shaded), (edge, side), (width, panel), (owner.width, window),
             shaded && !horizontal(side) ? panel : window);
    backdrop.height = BIND((dim, shaded), (edge, side), (height, panel),
                           (owner.height, window),
                           shaded && horizontal(side) ? panel : window);
}

color drawer::backdrop_color() const
{
    auto value = resolved_theme().modal_scrim;
    value.a =
        static_cast<std::uint8_t>(std::lround(*position * (modal ? 128 : 31)));
    return value;
}

void drawer::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const auto side = *edge;
    const bool along_x = horizontal(side);
    const auto w = *width;
    const auto h = *height;
    detail::fill_rounded_rect(ctx, 0, 0, w, h, 0, palette.window_background);
    detail::fill_rounded_rect(
        ctx, side == left_edge ? std::max(unit{0}, w - 1) : 0,
        side == top_edge ? std::max(unit{0}, h - 1) : 0,
        along_x ? std::min(w, unit{1}) : w, along_x ? h : std::min(h, unit{1}),
        0, palette.border);
}

void drawer::update_implicit_size()
{
    // The content plus the edge line on the inner side, which is the padding
    // of a Qt Quick Controls Drawer.
    auto* content = single_content_child();
    const unit content_width = content ? *content->implicit_width : unit{0};
    const unit content_height = content ? *content->implicit_height : unit{0};
    const bool along_x = horizontal(*edge);
    implicit_width = content_width + (along_x ? 1 : 0);
    implicit_height = content_height + (along_x ? 0 : 1);
}

void drawer::dismiss()
{
    if (interactive)
    {
        popup::dismiss();
    }
}

std::shared_ptr<transition_playback>
    drawer::play_visibility_transition(bool entering,
                                       std::function<void()> finished)
{
    animation_.reset();
    finish_enter_after_swipe_ = {};
    if (entering && dragging_)
    {
        finish_enter_after_swipe_ = std::move(finished);
        return {};
    }
    dragging_ = false;
    const unit target = entering ? 1 : 0;
    if (entering ? *enter : *exit)
    {
        auto self = tracking_from(this);
        position_writer_.publish(target);
        if (self)
        {
            return popup::play_visibility_transition(entering,
                                                     std::move(finished));
        }
        return {};
    }
    animate_position(target, std::move(finished));
    return {};
}

void drawer::animate_position(unit target, std::function<void()> finished)
{
    animation_.reset();
    auto* owner = scene();
    const auto palette = resolved_theme();
    const auto duration = static_cast<int>(std::lround(
        std::abs(*position - target) * palette.medium_animation_duration));
    if (!owner || !palette.animations_enabled || duration <= 0)
    {
        position_writer_.publish(target);
        if (finished)
        {
            finished();
        }
        return;
    }

    animated_position_ = *position;
    auto animation = make_ptr<number_animation>(owner->runtime_service(),
                                                animated_position_);
    animation->from = *position;
    animation->to = target;
    animation->duration = duration;
    animation->easing = easing::in_out_quad;
    animation->finished += [finished = std::move(finished)] {
        if (finished)
        {
            finished();
        }
    };
    animation_ = std::move(animation);
    animation_->start();
}

bool drawer::can_start_swipe(point scene_position) const
{
    const auto* owner = scene();
    if (!owner || !interactive || !effectively_enabled() || dragging_ ||
        extent() <= 0 || (*visible && !*opened))
    {
        return false;
    }
    for (const auto& item : owner->overlay()->children())
    {
        const auto* other =
            item ? dynamic_cast<const popup*>(item.get()) : nullptr;
        if (other && other != this && *other->visible &&
            (*other->modal ||
             other->contains_point(scene_position.x, scene_position.y)))
        {
            return false;
        }
    }
    if (opened)
    {
        return contains_point(scene_position.x, scene_position.y);
    }
    const auto side = *edge;
    const auto offset = from_start(side)   ? 0
                        : horizontal(side) ? *owner->width
                                           : *owner->height;
    return *drag_margin > 0 &&
           inward(side, scene_position) + offset <= *drag_margin;
}

void drawer::begin_swipe()
{
    animation_.reset();
    dragging_ = true;
    if (!visible)
    {
        open();
    }
}

void drawer::update_swipe(unit initial, unit distance)
{
    if (dragging_ && extent() > 0)
    {
        position_writer_.publish(
            std::clamp(initial + distance / extent(), unit{0}, unit{1}));
    }
}

void drawer::end_swipe(bool open)
{
    if (!std::exchange(dragging_, false))
    {
        return;
    }
    if (open)
    {
        animate_position(1, std::exchange(finish_enter_after_swipe_, {}));
    }
    else
    {
        close();
    }
}

unit drawer::extent() const
{
    return horizontal(*edge) ? *width : *height;
}

} // namespace circle
