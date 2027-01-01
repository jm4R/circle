#include <circle/scene.hpp>

#include <circle/file_dialog.hpp>

#include "private/apple_keys.hpp"
#include "private/mnemonic.hpp"

#include <circle/accessibility.hpp>
#include <circle/drag.hpp>

#include <circle/pointer_handler.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>

#include <private/context_access.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace circle {

namespace {

bool belongs_to_subtree(const item* candidate, const item& subtree)
{
    for (auto* current = candidate; current; current = current->parent().get())
    {
        if (current == &subtree)
        {
            return true;
        }
    }
    return false;
}

constexpr int max_polish_iterations = 1000;

} // namespace

scene::scene(unit w, unit h) : scene{runtime::current_required(), w, h} {}

scene::scene(circle::runtime& runtime, unit w, unit h)
    : width{w},
      height{h},
      content_item_{make_ptr<scene_content_item>(*this)},
      overlay_{make_ptr<scene_content_item>(*this)},
      root_{make_ptr<scene_content_item>(*this)},
      runtime_{&runtime}
{
    root_->width = BIND_EQ(width);
    root_->height = BIND_EQ(height);
    content_item_->width = BIND_EQ(width);
    content_item_->height = BIND_EQ(height);
    overlay_->width = BIND_EQ(width);
    overlay_->height = BIND_EQ(height);
    root_->add(item::tracking_from(content_item_.get()));
    root_->add(item::tracking_from(overlay_.get()));
    width.value_changed() += [this]() { request_update(); };
    height.value_changed() += [this]() { request_update(); };
    theme.value_changed() += [this]() {
        root_->notify_theme_changed();
        request_update();
    };
    runtime_->notify_wake();
}

scene::~scene()
{
    runtime_->require_owner_thread();
    runtime_activation activation{*runtime_};
    platform_services_ = {};
    runtime_->detach_shortcuts(*this);
    if (auto* adapter = std::exchange(accessibility_adapter_, nullptr))
    {
        adapter->detached(*this);
    }
    detach_subtree(*root_);
}

void scene::request_update()
{
    runtime_->require_owner_thread();
    accessibility_dirty_ = true;
    if (!update_pending_)
    {
        update_pending_ = true;
        update_requested();
        runtime_->notify_wake();
    }
}

void scene::restore_update_after_failed_render(bool was_pending)
{
    if (update_pending_)
    {
        return;
    }
    if (was_pending)
    {
        update_pending_ = true;
    }
    else
    {
        request_update();
    }
}

void scene::abort_frame(render_target& target, gfx::context& ctx) noexcept
{
    target.abort_frame(ctx);
}

render_result scene::render(render_target& target, render_options options)
{
    return render_frame(target, options, frame_kind::presentation);
}

render_result scene::render_frame(render_target& target, render_options options,
                                  frame_kind kind)
{
    runtime_->require_owner_thread();
    runtime_activation activation{*runtime_};
    if (rendering_)
    {
        return render_result::busy;
    }
    const bool presentation = kind == frame_kind::presentation;
    rendering_ = true;
    const bool pending_on_entry = update_pending_;
    struct rendering_guard
    {
        scene& owner;
        ~rendering_guard() { owner.rendering_ = false; }
    } guard{*this};

    try
    {
        // Changes made while polishing belong to this frame.
        root_->polish_tree();
        update_hover(false);
        root_->polish_tree();
        if (presentation)
        {
            flush_accessibility();
            update_input_method_area();
            update_pending_ = false;
        }

        gfx::context ctx;
        if (!target.begin_frame(ctx))
        {
            if (presentation)
            {
                restore_update_after_failed_render(pending_on_entry);
            }
            return render_result::target_unavailable;
        }
        gfx::runtime_of(ctx) = runtime_;
        struct frame_guard
        {
            scene& owner;
            render_target& target;
            gfx::context& context;
            bool active{true};

            ~frame_guard()
            {
                if (active)
                {
                    owner.abort_frame(target, context);
                }
            }
        } frame{*this, target, ctx};

        if (!ctx.canvas)
        {
            if (presentation)
            {
                restore_update_after_failed_render(pending_on_entry);
            }
            return render_result::target_unavailable;
        }

        ctx.opacity = 1.0f;
        switch (options.background)
        {
        case render_background::theme:
        {
            const auto background = theme->window_background;
            ctx.canvas->clear(SkColorSetARGB(background.a, background.r,
                                             background.g, background.b));
            break;
        }
        case render_background::transparent:
            ctx.canvas->clear(SK_ColorTRANSPARENT);
            break;
        case render_background::preserve:
            break;
        }
        root_->render(ctx);
        target.end_frame(ctx);
        frame.active = false;
    }
    catch (...)
    {
        if (presentation)
        {
            restore_update_after_failed_render(pending_on_entry);
        }
        throw;
    }

    if (presentation)
    {
        if (hover_dirty_)
        {
            request_update();
        }
        frame_rendered();
    }
    return render_result::rendered;
}

render_result scene::render_if_needed(render_target& target,
                                      render_options options)
{
    if (!update_pending_)
    {
        return render_result::up_to_date;
    }
    return render(target, options);
}

void scene::render_snapshot(render_target& target, render_options options)
{
    switch (render_frame(target, options, frame_kind::snapshot))
    {
    case render_result::busy:
        throw std::logic_error("scene snapshot cannot run during rendering");
    case render_result::target_unavailable:
        throw std::runtime_error("scene snapshot target is unavailable");
    default:
        break;
    }
}

gfx::texture scene::snapshot(float device_pixel_ratio, render_options options)
{
    runtime_->require_owner_thread();
    if (width <= 0.0f || height <= 0.0f)
    {
        return {};
    }
    raster_target target{
        static_cast<unsigned>(std::ceil(static_cast<float>(*width))),
        static_cast<unsigned>(std::ceil(static_cast<float>(*height))),
        device_pixel_ratio};
    render_snapshot(target, options);
    return target.texture();
}

void scene::send_pointer_event(pointer_event& value)
{
    event wrapped;
    wrapped.type = event_type::pointer;
    wrapped.pointer = value;
    send_event(wrapped);
    value.accepted = wrapped.pointer.accepted;
}

void scene::send_wheel_event(wheel_event& value)
{
    event wrapped;
    wrapped.type = event_type::wheel;
    wrapped.wheel = value;
    send_event(wrapped);
    value.accepted = wrapped.wheel.accepted;
}

void scene::send_key_event(key_event& value)
{
    runtime_->require_owner_thread();
    runtime_activation activation{*runtime_};
    on_key_event(value);
}

void scene::send_text_input_event(text_input_event& value)
{
    event wrapped;
    wrapped.type = event_type::text_input;
    wrapped.text_input = value;
    send_event(wrapped);
    value.accepted = wrapped.text_input.accepted;
}

void scene::send_input_method_event(input_method_event& value)
{
    event wrapped;
    wrapped.type = event_type::input_method;
    wrapped.input_method = value;
    send_event(wrapped);
    value.accepted = wrapped.input_method.accepted;
}

void scene::send_event(event& ev)
{
    runtime_->require_owner_thread();
    runtime_activation activation{*runtime_};
    switch (ev.type)
    {
    case event_type::pointer:
        route_pointer_event(ev);
        break;
    case event_type::wheel:
        on_mouse_wheel(ev);
        break;
    case event_type::key:
        on_key_event(ev.key);
        break;
    case event_type::text_input:
    case event_type::input_method:
        if (focused_item_)
        {
            focused_item_->on_event(ev);
        }
        break;
    default:
        break;
    }
}

void scene::route_pointer_event(event& ev)
{
    const auto generation = pointer_generation_;
    auto& pointer = ev.pointer;
    if (pointer.device != pointer_device_type::touch &&
        pointer.type != pointer_event_type::cancel)
    {
        hover_pointer_ = pointer;
    }
    if (pointer.device == pointer_device_type::mouse)
    {
        const auto state = std::find_if(mouse_button_states_.begin(),
                                        mouse_button_states_.end(),
                                        [&pointer](const auto& value) {
                                            return value.first == pointer.id;
                                        });
        if (pointer.type == pointer_event_type::cancel ||
            pointer.buttons == mouse_buttons::none)
        {
            if (state != mouse_button_states_.end())
            {
                mouse_button_states_.erase(state);
            }
        }
        else if (state != mouse_button_states_.end())
        {
            state->second = pointer.buttons;
        }
        else
        {
            mouse_button_states_.emplace_back(pointer.id, pointer.buttons);
        }
    }
    auto* route = find_route(pointer.device, pointer.id);
    const bool continues_sequence = route != nullptr;

    switch (pointer.type)
    {
    case pointer_event_type::move:
        on_mouse_motion(ev, route);
        break;
    case pointer_event_type::press:
        // Only the first press picks the grabber; further buttons of the
        // same sequence go to it without restarting pointer handlers.
        if (route)
        {
            if (route->item_grab)
            {
                route->item_grab->on_event(ev);
            }
        }
        else
        {
            pointer_routes_.push_back({pointer.device, pointer.id});
            on_mouse_press(ev, pointer_routes_.back());
        }
        if (pointer_generation_ != generation)
        {
            break;
        }
        if (auto* current = find_route(pointer.device, pointer.id))
        {
            current->consumed |= pointer.accepted;
            // A press nothing took does not start a sequence.
            if (!continues_sequence && !pointer.accepted &&
                !current->item_grab && current->handlers.empty())
            {
                erase_route(*current);
            }
        }
        break;
    case pointer_event_type::release:
        if (route)
        {
            on_mouse_release(ev, *route);
        }
        break;
    case pointer_event_type::cancel:
        if (route)
        {
            cancel_route(*route);
        }
        break;
    }
    if (pointer_generation_ != generation)
    {
        return;
    }
    route = find_route(pointer.device, pointer.id);
    // Items only decide on press; the rest of a consumed sequence
    // belongs to Circle regardless of which item it passes over.
    if (continues_sequence && route && route->consumed)
    {
        pointer.accepted = true;
    }
    if (route && (pointer.type == pointer_event_type::cancel ||
                  (pointer.type == pointer_event_type::release &&
                   pointer.buttons == mouse_buttons::none)))
    {
        erase_route(*route);
    }
}

scene::pointer_route* scene::find_route(pointer_device_type device,
                                        std::uint64_t id)
{
    for (auto& route : pointer_routes_)
    {
        if (route.device == device && route.id == id)
        {
            return &route;
        }
    }
    return nullptr;
}

void scene::erase_route(const pointer_route& route)
{
    pointer_routes_.remove_if([&route](const pointer_route& candidate) {
        return &candidate == &route;
    });
}

bool scene::grabbed_by_route(const item* candidate) const
{
    return std::any_of(pointer_routes_.begin(), pointer_routes_.end(),
                       [candidate](const pointer_route& route) {
                           return route.item_grab.get() == candidate;
                       });
}

void scene::on_key_event(key_event& ev)
{
    const bool is_down = ev.type == key_event_type::press;
    const bool overridden =
        focused_item_ && focused_item_->overrides_shortcut(ev);
    if (is_down && !overridden && runtime_->dispatch_shortcut(*this, ev))
    {
        return;
    }
    if (is_down && dispatch_mnemonic(ev))
    {
        ev.accepted = true;
        return;
    }

    // Like Qt, the parent is read only for an unaccepted event, so a handler
    // may destroy the item it runs on after accepting the key.
    for (auto current = focused_item_; current && !ev.accepted;)
    {
        if (is_down)
        {
            current->key_pressed(ev);
        }
        else
        {
            current->key_released(ev);
        }
        if (ev.accepted || !current)
        {
            break;
        }
        current = current->parent();
    }

    const auto blocking =
        key_modifiers::control | key_modifiers::alt | key_modifiers::meta;
    if (is_down && !ev.accepted && ev.key == key_code::tab &&
        (ev.modifiers & blocking) == key_modifiers::none)
    {
        const bool forward =
            (ev.modifiers & key_modifiers::shift) == key_modifiers::none;
        ev.accepted = move_focus(forward);
    }
}

bool scene::dispatch_mnemonic(const key_event& ev)
{
    // Option types letters on macOS, which has no mnemonics.
    if (detail::apple_keyboard())
    {
        return false;
    }
    const auto blocking = key_modifiers::control | key_modifiers::meta;
    if ((ev.modifiers & key_modifiers::alt) == key_modifiers::none ||
        (ev.modifiers & blocking) != key_modifiers::none || ev.auto_repeat)
    {
        return false;
    }
    const auto key =
        detail::mnemonic_key_of(static_cast<std::uint32_t>(ev.key));
    if (key == 0)
    {
        return false;
    }
    item* scope = focused_item_.get();
    while (scope && !scope->tab_fence_ && scope->parent())
    {
        scope = scope->parent().get();
    }
    if (!scope)
    {
        scope = root_.get();
    }
    std::vector<item_ptr> matches;
    const auto collect = [&](item& current, auto& self) -> void {
        if (!current.visible || !current.enabled)
        {
            return;
        }
        if (current.mnemonic_key() == key)
        {
            matches.push_back(item::tracking_from(&current));
        }
        for (auto& child : current.children_)
        {
            if (child && !child->tab_fence_)
            {
                self(*child, self);
            }
        }
    };
    collect(*scope, collect);
    if (matches.empty())
    {
        return false;
    }
    if (matches.size() == 1)
    {
        matches.front()->activate_mnemonic();
        return true;
    }
    std::size_t next = 0;
    for (std::size_t i = 0; i < matches.size(); ++i)
    {
        if (matches[i] == focused_item_.get())
        {
            next = (i + 1) % matches.size();
            break;
        }
    }
    matches[next]->force_active_focus(circle::focus_reason::shortcut);
    return true;
}

bool scene::move_focus(bool forward)
{
    runtime_->require_owner_thread();
    item_ptr start = focused_item_;
    if (!start)
    {
        start = item::tracking_from(root_.get());
    }
    auto next = start->next_item_in_focus_chain(forward);
    if (!next || !next->active_focus_on_tab)
    {
        return false;
    }
    next->force_active_focus(forward ? circle::focus_reason::tab
                                     : circle::focus_reason::backtab);
    return true;
}

void scene::on_mouse_motion(event& ev, pointer_route* route)
{
    item* grabbed = route ? route->item_grab.get() : nullptr;
    if (ev.pointer.device == pointer_device_type::touch)
    {
        if (grabbed)
        {
            grabbed->on_event(ev);
        }
        if (route)
        {
            update_pointer_handlers(ev, *route, false);
        }
        return;
    }

    const auto generation = pointer_generation_;
    ev.pointer.accepted |= update_hover(true);
    if (pointer_generation_ == generation && route)
    {
        if (auto* current = find_route(ev.pointer.device, ev.pointer.id))
        {
            update_pointer_handlers(ev, *current, false);
        }
    }
}

bool scene::update_hover(bool deliver_motion)
{
    if (!hover_pointer_)
    {
        hover_dirty_ = false;
        return false;
    }
    if (!deliver_motion && !hover_dirty_)
    {
        return false;
    }
    hover_dirty_ = false;
    const auto pointer = *hover_pointer_;
    const auto generation = pointer_generation_;
    item_ptr grabbed;
    if (auto* route = find_route(pointer.device, pointer.id))
    {
        grabbed = route->item_grab;
    }
    std::vector<item_ptr> hits;
    if (grabbed)
    {
        hits.push_back(grabbed);
    }
    else
    {
        root_->collect_items_at(pointer.position.x, pointer.position.y, hits);
    }
    std::vector<item_ptr> next;
    for (auto& candidate : hits)
    {
        if (candidate && (candidate == grabbed || candidate->is_hover_target()))
        {
            for (auto* current = candidate.get(); current;
                 current = current->parent().get())
            {
                if (current->is_hover_target() &&
                    current->contains_point(pointer.position.x,
                                            pointer.position.y))
                {
                    next.push_back(item::tracking_from(current));
                }
            }
            break;
        }
    }
    const auto includes = [](const auto& values, const item* candidate) {
        return std::any_of(values.begin(), values.end(),
                           [candidate](const auto& value) {
                               return value.get() == candidate;
                           });
    };
    if (grabbed)
    {
        for (auto& value : hovered_items_)
        {
            if (value && value != grabbed && value->is_hover_target() &&
                belongs_to_subtree(value.get(), *grabbed))
            {
                next.push_back(value);
            }
        }
    }
    auto previous = hovered_items_;
    hovered_items_ = next;
    if (grabbed && !includes(next, grabbed.get()))
    {
        hovered_items_.push_back(grabbed);
    }
    for (auto& value : previous)
    {
        if (value && !includes(next, value.get()) && value != grabbed)
        {
            value->on_hover(false);
            if (pointer_generation_ != generation)
            {
                return false;
            }
        }
    }
    for (auto it = next.rbegin(); it != next.rend(); ++it)
    {
        if (*it)
        {
            (*it)->on_hover(true);
            if (pointer_generation_ != generation)
            {
                return false;
            }
        }
    }
    bool accepted = false;
    if (deliver_motion)
    {
        event motion;
        motion.type = event_type::pointer;
        motion.pointer = pointer;
        for (auto& value : next)
        {
            if (value && !(grabbed && value != grabbed &&
                           belongs_to_subtree(value.get(), *grabbed)))
            {
                value->on_event(motion);
                accepted |= motion.pointer.accepted;
                if (pointer_generation_ != generation)
                {
                    return false;
                }
            }
        }
        if (grabbed && !includes(next, grabbed.get()))
        {
            grabbed->on_event(motion);
            accepted |= motion.pointer.accepted;
            if (pointer_generation_ != generation)
            {
                return false;
            }
        }
    }
    auto* cursor_target =
        root_->find_mouse_target(pointer.position.x, pointer.position.y);
    set_cursor(cursor_target ? *cursor_target->cursor_shape
                             : cursor_shape::arrow_cursor);
    return accepted;
}

void scene::on_mouse_press(event& ev, pointer_route& route)
{
    const auto generation = pointer_generation_;
    const auto device = ev.pointer.device;
    const auto id = ev.pointer.id;
    // As in Qt Quick, a press nobody accepts (a MouseArea ignoring that
    // button, a rejected pressed handler) goes on to the items below.
    std::vector<item_ptr> candidates;
    root_->collect_items_at(ev.pointer.position.x, ev.pointer.position.y,
                            candidates, true);
    for (auto& candidate : candidates)
    {
        if (!candidate || !candidate->is_mouse_target())
        {
            continue;
        }
        // An item keeps the one point that pressed it, as QML MouseArea does.
        if (grabbed_by_route(candidate.get()))
        {
            break;
        }
        route.item_grab = candidate;
        ev.pointer.accepted = false;
        candidate->on_event(ev);
        if (pointer_generation_ != generation)
        {
            return;
        }
        if (ev.pointer.accepted)
        {
            break;
        }
        route.item_grab = {};
    }
    if (auto* current = find_route(device, id))
    {
        begin_pointer_handlers(ev, *current, ev.pointer.position.x,
                               ev.pointer.position.y);
    }
}

void scene::on_mouse_release(event& ev, pointer_route& route)
{
    if (ev.pointer.device == pointer_device_type::touch)
    {
        const auto generation = pointer_generation_;
        std::vector<pointer_event> stationary;
        for (auto& other : pointer_routes_)
        {
            if (other.device != pointer_device_type::touch ||
                other.id == ev.pointer.id || !other.exclusive ||
                !other.exclusive->active)
            {
                continue;
            }
            auto point = ev.pointer;
            point.id = other.id;
            point.type = pointer_event_type::move;
            point.button = mouse_button::none;
            point.buttons = other.exclusive->last_point_.pressed_buttons;
            point.position = other.exclusive->last_point_.scene_position;
            point.pressure = other.exclusive->last_point_.pressure;
            point.accepted = false;
            stationary.push_back(point);
        }
        for (auto& point : stationary)
        {
            if (auto* other = find_route(point.device, point.id))
            {
                event motion;
                motion.type = event_type::pointer;
                motion.pointer = point;
                update_pointer_handlers(motion, *other, false);
                if (pointer_generation_ != generation)
                {
                    return;
                }
            }
        }
    }
    // Releasing one of several held buttons keeps the grab for the rest.
    const bool ends_sequence = ev.pointer.buttons == mouse_buttons::none;
    const auto generation = pointer_generation_;
    const auto device = ev.pointer.device;
    const auto id = ev.pointer.id;
    if (auto grabbed = route.item_grab)
    {
        grabbed->on_event(ev);
    }
    if (pointer_generation_ != generation)
    {
        return;
    }
    if (auto* current = find_route(device, id))
    {
        if (ends_sequence)
        {
            current->item_grab = {};
        }
        update_pointer_handlers(ev, *current, ends_sequence);
    }
}

void scene::update_input_method_area()
{
    std::optional<rect> area;
    std::optional<input_method_state> state;
    if (focused_item_)
    {
        area = focused_item_->input_method_area();
        state = focused_item_->input_method_query();
    }
    if (area && !(area == input_method_area_))
    {
        if (const auto set_area = platform_services_.set_text_input_area)
        {
            set_area(*area);
        }
    }
    input_method_area_ = area;
    auto current = state ? std::move(*state) : input_method_state{};
    if (current != input_method_state_)
    {
        input_method_state_ = std::move(current);
        if (const auto set_state = platform_services_.set_input_method_state)
        {
            set_state(input_method_state_);
        }
    }
}

void scene::set_input_panel_state(bool visible, rect area)
{
    runtime_->require_owner_thread();
    input_panel_rectangle.set(visible ? area : rect{});
    input_panel_visible.set(visible);
}

void scene::cancel_pointer_sequence()
{
    runtime_->require_owner_thread();
    ++pointer_generation_;
    mouse_button_states_.clear();
    auto routes = std::move(pointer_routes_);
    pointer_routes_.clear();
    for (auto& route : routes)
    {
        cancel_route_state(route);
    }
}

void scene::cancel_route(pointer_route& route)
{
    cancel_route_state(route);
}

void scene::cancel_route_state(pointer_route& route)
{
    if (auto grabbed = std::exchange(route.item_grab, {}))
    {
        grabbed->cancel_pointer_state();
    }
    auto handlers = std::move(route.handlers);
    route.handlers.clear();
    route.exclusive = {};
    for (auto& handler : handlers)
    {
        if (handler)
        {
            handler->cancel_grab();
        }
    }
}

void scene::begin_pointer_handlers(event& ev, pointer_route& route,
                                   float scene_x, float scene_y)
{
    const auto generation = pointer_generation_;
    std::vector<pointer_handler_ptr> candidates;
    root_->collect_pointer_handlers(scene_x, scene_y, candidates);
    for (auto& handler : candidates)
    {
        if (!handler ||
            handler->grab_state_ != pointer_handler::grab_state::none)
        {
            continue;
        }
        const auto result = handler->deliver(ev);
        if (pointer_generation_ != generation)
        {
            return;
        }
        if (!handler)
        {
            continue;
        }
        if (result == pointer_handler::event_result::grab_passive)
        {
            route.handlers.push_back(handler);
            ev.pointer.accepted = true;
            handler->set_grab(pointer_handler::grab_state::passive);
            if (pointer_generation_ != generation)
            {
                return;
            }
        }
        else if (result == pointer_handler::event_result::grab_exclusive)
        {
            route.handlers.push_back(handler);
            const bool grabbed = request_exclusive(route, *handler);
            if (pointer_generation_ != generation)
            {
                return;
            }
            if (grabbed)
            {
                ev.pointer.accepted = true;
            }
            else
            {
                route.handlers.pop_back();
            }
        }
    }
}

void scene::update_pointer_handlers(event& ev, pointer_route& route,
                                    bool releasing)
{
    const auto generation = pointer_generation_;
    std::vector<pointer_handler_ptr> survivors;
    auto handlers = route.handlers;
    for (auto& handler : handlers)
    {
        if (!handler ||
            handler->grab_state_ == pointer_handler::grab_state::none)
        {
            continue;
        }
        const auto result = handler->deliver(ev);
        if (pointer_generation_ != generation)
        {
            return;
        }
        if (!handler)
        {
            continue;
        }
        if (releasing || result == pointer_handler::event_result::release)
        {
            handler->release_grab();
            if (pointer_generation_ != generation)
            {
                return;
            }
            continue;
        }
        if (result == pointer_handler::event_result::grab_exclusive)
        {
            request_exclusive(route, *handler);
            if (pointer_generation_ != generation)
            {
                return;
            }
        }
        if (handler &&
            handler->grab_state_ != pointer_handler::grab_state::none)
        {
            survivors.push_back(handler);
        }
    }
    survivors.erase(
        std::remove_if(survivors.begin(), survivors.end(),
                       [](const auto& handler) {
                           return !handler ||
                                  handler->grab_state_ ==
                                      pointer_handler::grab_state::none;
                       }),
        survivors.end());
    route.handlers = std::move(survivors);
    if (releasing || !route.exclusive ||
        route.exclusive->grab_state_ == pointer_handler::grab_state::none)
    {
        route.exclusive = {};
    }
}

bool scene::request_exclusive(pointer_route& route, pointer_handler& candidate)
{
    const auto generation = pointer_generation_;
    auto next = pointer_handler::tracking_from(&candidate);
    auto current = route.exclusive;
    if (current.get() == &candidate)
    {
        return true;
    }
    if (route.item_grab && (*candidate.grab_permissions &
                            pointer_handler::can_take_over_from_items) == 0)
    {
        return false;
    }
    if (current)
    {
        const auto* incumbent = current.get();
        const bool same_type = typeid(*incumbent) == typeid(candidate);
        const auto take =
            same_type
                ? pointer_handler::can_take_over_from_handlers_of_same_type
                : pointer_handler::
                      can_take_over_from_handlers_of_different_type;
        const auto approve =
            same_type
                ? pointer_handler::approves_take_over_by_handlers_of_same_type
                : pointer_handler::
                      approves_take_over_by_handlers_of_different_type;
        if ((*candidate.grab_permissions & take) == 0 ||
            (*current->grab_permissions & approve) == 0)
        {
            return false;
        }
    }
    if (auto previous = std::exchange(route.item_grab, {}))
    {
        previous->cancel_pointer_state();
        if (pointer_generation_ != generation || !next)
        {
            return false;
        }
    }
    if (current)
    {
        current->cancel_grab();
        if (pointer_generation_ != generation || !next)
        {
            return false;
        }
    }
    route.exclusive = next;
    next->set_grab(pointer_handler::grab_state::exclusive_grab);
    return pointer_generation_ == generation && next &&
           next->grab_state_ == pointer_handler::grab_state::exclusive_grab;
}

void scene::on_mouse_wheel(event& ev)
{
    const float mx = ev.wheel.position.x;
    const float my = ev.wheel.position.y;
    item* target = root_->find_mouse_target(mx, my);
    for (item* cur = target; cur && !ev.wheel.accepted;
         cur = cur->parent().get())
    {
        cur->on_event(ev);
    }
}

void scene::detach_subtree(item& subtree, const item_ptr* destroying)
{
    const auto belongs = [&](const item_ptr& candidate) {
        if (!destroying)
        {
            return belongs_to_subtree(candidate.get(), subtree);
        }

        // The link to a dying ancestor has expired but still identifies it.
        auto* current = &candidate;
        while (!current->owner_equal(*destroying))
        {
            if (!*current)
            {
                return false;
            }
            current = &(*current)->parent();
        }
        return true;
    };
    if (belongs(focused_item_))
    {
        item* fallback = nullptr;
        for (auto* current = subtree.parent().get(); current;
             current = current->parent().get())
        {
            if (current->focus_scope_ && current->parent() &&
                current->active_focus)
            {
                fallback = current;
                break;
            }
        }
        set_active_focus(fallback, circle::focus_reason::other);
    }

    const auto generation = pointer_generation_;
    for (auto& route : pointer_routes_)
    {
        std::vector<pointer_handler_ptr> survivors;
        survivors.reserve(route.handlers.size());
        for (auto& handler : route.handlers)
        {
            if (!handler)
            {
                continue;
            }
            if (belongs(handler->parent_))
            {
                handler->cancel_grab();
                if (pointer_generation_ != generation)
                {
                    return;
                }
                continue;
            }
            survivors.push_back(handler);
        }
        route.handlers = std::move(survivors);
        if (route.exclusive && belongs(route.exclusive->parent_))
        {
            route.exclusive = {};
        }
        if (belongs(route.item_grab))
        {
            if (route.item_grab)
            {
                route.item_grab->cancel_pointer_state();
                if (pointer_generation_ != generation)
                {
                    return;
                }
            }
            route.item_grab = {};
        }
    }

    std::vector<item_ptr> departed;
    hovered_items_.erase(std::remove_if(hovered_items_.begin(),
                                        hovered_items_.end(),
                                        [&](const auto& value) {
                                            if (belongs(value))
                                            {
                                                departed.push_back(value);
                                                return true;
                                            }
                                            return !value;
                                        }),
                         hovered_items_.end());
    for (auto& value : departed)
    {
        if (value)
        {
            value->on_hover(false);
        }
    }
    if (!departed.empty())
    {
        set_cursor(cursor_shape::arrow_cursor);
    }
}

void scene::enqueue_polish(item& value)
{
    polish_queue_.push_back(item::tracking_from(&value));
}

void scene::drain_polish_queue()
{
    for (int iteration = 0; !polish_queue_.empty(); ++iteration)
    {
        auto next = std::move(polish_queue_.back());
        polish_queue_.pop_back();
        if (next && next->scene() == this)
        {
            next->ensure_polished();
        }
        if (iteration >= max_polish_iterations)
        {
            polish_queue_.clear();
            break;
        }
    }
}

void scene::set_active_focus(item* target, circle::focus_reason reason)
{
    if (focused_item_.get() == target &&
        (target || focused_item_.owner_equal(item_ptr{})))
    {
        if (target && reason != circle::focus_reason::other)
        {
            target->focus_reason_ = reason;
        }
        return;
    }
    std::vector<item_ptr> gaining;
    for (auto* current = target; current; current = current->parent().get())
    {
        if (current == target || (current->focus_scope_ && current->parent()))
        {
            gaining.push_back(item::tracking_from(current));
        }
    }
    auto losing = std::exchange(
        focused_item_, target ? item::tracking_from(target) : item_ptr{});
    // Not every item repaints when it gains or loses the focus.
    invalidate_accessibility();
    // A new text-input session must receive its area even if unchanged.
    input_method_area_.reset();
    const auto is_gaining = [&gaining](const item* candidate) {
        return std::any_of(gaining.begin(), gaining.end(),
                           [candidate](const auto& entry) {
                               return entry.get() == candidate;
                           });
    };
    std::vector<item_ptr> lost;
    for (auto* current = losing.get(); current;
         current = current->parent().get())
    {
        if ((current == losing.get() || current->focus_scope_) &&
            current->active_focus && !is_gaining(current))
        {
            lost.push_back(item::tracking_from(current));
        }
    }
    for (auto& entry : lost)
    {
        if (entry)
        {
            entry->focus_reason_ = reason;
            entry->set_active_focus_state(false);
        }
        if (focused_item_.get() != target)
        {
            return;
        }
    }
    for (auto it = gaining.rbegin(); it != gaining.rend(); ++it)
    {
        if (*it && !(*it)->active_focus)
        {
            (*it)->focus_reason_ = reason;
            (*it)->set_active_focus_state(true);
        }
        if (focused_item_.get() != target)
        {
            return;
        }
    }
    if (accessibility_adapter_)
    {
        accessibility_adapter_->focus_changed(*this, target);
    }
}

// The functions are copied before the call, because a host may replace its
// services from inside of one.
void scene::set_platform_services(circle::platform_services services)
{
    runtime_->require_owner_thread();
    platform_services_ = std::move(services);
}

void scene::set_cursor(cursor_shape shape)
{
    if (const auto set = platform_services_.set_cursor)
    {
        set(shape);
    }
}

void scene::start_text_input(input_method_hints hints)
{
    if (const auto start = platform_services_.start_text_input)
    {
        start(hints);
    }
}

void scene::stop_text_input()
{
    if (const auto stop = platform_services_.stop_text_input)
    {
        stop();
    }
}

std::string scene::clipboard_text() const
{
    const auto read = platform_services_.read_clipboard;
    return read ? read() : std::string{};
}

void scene::set_clipboard_text(const std::string& text)
{
    if (const auto write = platform_services_.write_clipboard)
    {
        write(text);
    }
}

void scene::request_clipboard_text(
    std::function<void(std::string)> receive) const
{
    const auto request = platform_services_.request_clipboard;
    if (!request)
    {
        receive(clipboard_text());
        return;
    }
    request([owner = runtime_, lifetime = runtime_->lifetime(),
             receive = std::move(receive)](std::string text) {
        if (!lifetime.expired())
        {
            runtime_activation activation{*owner};
            receive(std::move(text));
        }
    });
}

bool scene::has_asynchronous_clipboard() const
{
    return static_cast<bool>(platform_services_.request_clipboard);
}

bool scene::show_file_dialog(file_dialog_request request)
{
    const auto show = platform_services_.show_file_dialog;
    if (!show)
    {
        return false;
    }
    show(std::move(request));
    return true;
}

std::optional<drop_action>
    scene::start_platform_drag(const platform_drag_request& request)
{
    const auto start = platform_services_.start_drag;
    return start ? start(request) : std::nullopt;
}

} // namespace circle
