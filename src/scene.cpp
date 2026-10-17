#include <circle/scene.hpp>

#include <circle/accessibility.hpp>

#include <circle/pointer_handler.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>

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
    for (auto* current = candidate; current; current = current->parent.get())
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
      content_item{make_ptr<scene_content_item>(*this)},
      overlay{make_ptr<scene_content_item>(*this)},
      root_{make_ptr<scene_content_item>(*this)},
      runtime_{&runtime}
{
    root_->width = BIND_EQ(width);
    root_->height = BIND_EQ(height);
    content_item->width = BIND_EQ(width);
    content_item->height = BIND_EQ(height);
    overlay->width = BIND_EQ(width);
    overlay->height = BIND_EQ(height);
    root_->add(item::tracking_from(content_item.get()));
    root_->add(item::tracking_from(overlay.get()));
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
        ctx.runtime_service = runtime_;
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
            ctx.clear_color = SkColorSetARGB(background.a, background.r,
                                             background.g, background.b);
            ctx.canvas->clear(ctx.clear_color);
            break;
        }
        case render_background::transparent:
            ctx.clear_color = SK_ColorTRANSPARENT;
            ctx.canvas->clear(ctx.clear_color);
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
    const bool continues_sequence =
        pointer_sequence_ && pointer_sequence_->device == pointer.device &&
        pointer_sequence_->id == pointer.id;
    if (pointer_sequence_ && !continues_sequence)
    {
        pointer.accepted = false;
        return;
    }

    switch (pointer.type)
    {
    case pointer_event_type::move:
        on_mouse_motion(ev);
        break;
    case pointer_event_type::press:
        // Only the first press picks the grabber; further buttons of the
        // same sequence go to it without restarting pointer handlers.
        if (continues_sequence)
        {
            if (mouse_grab_)
            {
                mouse_grab_->on_event(ev);
            }
        }
        else
        {
            on_mouse_press(ev);
        }
        if (pointer_generation_ != generation)
        {
            break;
        }
        if (!pointer_sequence_)
        {
            pointer_sequence_ = pointer_sequence{pointer.device, pointer.id};
        }
        pointer_sequence_->consumed |= pointer.accepted;
        break;
    case pointer_event_type::release:
        on_mouse_release(ev);
        break;
    case pointer_event_type::cancel:
        on_pointer_cancel();
        break;
    }
    // Items only decide on press; the rest of a consumed sequence
    // belongs to Circle regardless of which item it passes over.
    if (continues_sequence && pointer_sequence_ && pointer_sequence_->consumed)
    {
        pointer.accepted = true;
    }
    if (pointer.type == pointer_event_type::cancel ||
        (pointer.type == pointer_event_type::release &&
         pointer.buttons == mouse_buttons::none))
    {
        pointer_sequence_.reset();
    }
}

void scene::on_key_event(key_event& ev)
{
    const bool is_down = ev.type == key_event_type::press;
    if (is_down && runtime_->dispatch_shortcut(*this, ev))
    {
        return;
    }
    if (is_down && dispatch_mnemonic(ev))
    {
        ev.accepted = true;
        return;
    }

    for (auto current = focused_item_; current && !ev.accepted;
         current = current->parent)
    {
        if (is_down)
        {
            current->key_pressed(ev);
        }
        else
        {
            current->key_released(ev);
        }
    }

    const auto blocking = key_modifiers::alt | key_modifiers::meta;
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
    const auto blocking = key_modifiers::control | key_modifiers::meta;
    if ((ev.modifiers & key_modifiers::alt) == key_modifiers::none ||
        (ev.modifiers & blocking) != key_modifiers::none || ev.auto_repeat)
    {
        return false;
    }
    const auto key = static_cast<std::uint32_t>(ev.key);
    if (!((key >= 'a' && key <= 'z') || (key >= '0' && key <= '9')))
    {
        return false;
    }
    item* scope = focused_item_.get();
    while (scope && !scope->tab_fence_ && scope->parent)
    {
        scope = scope->parent.get();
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

void scene::on_mouse_motion(event& ev)
{
    if (ev.pointer.device == pointer_device_type::touch)
    {
        if (mouse_grab_)
        {
            mouse_grab_->on_event(ev);
        }
        update_pointer_handlers(ev, false);
        return;
    }

    item* new_hover =
        root_->find_mouse_target(ev.pointer.position.x, ev.pointer.position.y);
    item* old_hover = hovered_mouse_area_.get();
    item* grabbed = mouse_grab_.get();

    if (old_hover && old_hover != new_hover)
    {
        old_hover->on_event(ev);
    }

    if (new_hover)
    {
        new_hover->on_event(ev);
    }

    if (grabbed && grabbed != new_hover && grabbed != old_hover)
    {
        grabbed->on_event(ev);
    }

    hovered_mouse_area_ =
        new_hover ? item::tracking_from(new_hover) : item_ptr{};

    set_cursor(new_hover ? new_hover->cursor.get().c_str() : "default");
    update_pointer_handlers(ev, false);
}

void scene::on_mouse_press(event& ev)
{
    const auto generation = pointer_generation_;
    item* target =
        root_->find_mouse_target(ev.pointer.position.x, ev.pointer.position.y);
    if (target)
    {
        mouse_grab_ = item::tracking_from(target);
        target->on_event(ev);
    }
    if (pointer_generation_ != generation)
    {
        return;
    }
    begin_pointer_handlers(ev, ev.pointer.position.x, ev.pointer.position.y);
}

void scene::on_mouse_release(event& ev)
{
    // Releasing one of several held buttons keeps the grab for the rest.
    const bool ends_sequence = ev.pointer.buttons == mouse_buttons::none;
    if (mouse_grab_)
    {
        mouse_grab_->on_event(ev);
        if (ends_sequence)
        {
            mouse_grab_ = {};
        }
    }
    update_pointer_handlers(ev, ends_sequence);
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
        set_text_input_area(*area);
    }
    input_method_area_ = area;
    auto current = state ? std::move(*state) : input_method_state{};
    if (current != input_method_state_)
    {
        input_method_state_ = std::move(current);
        set_input_method_state(input_method_state_);
    }
}

void scene::set_input_panel_state(bool visible, rect area)
{
    runtime_->require_owner_thread();
    input_panel_rectangle_ = visible ? area : rect{};
    input_panel_visible_ = visible;
}

void scene::cancel_pointer_sequence()
{
    runtime_->require_owner_thread();
    ++pointer_generation_;
    on_pointer_cancel();
    pointer_sequence_.reset();
}

void scene::on_pointer_cancel()
{
    if (mouse_grab_)
    {
        mouse_grab_->cancel_pointer_state();
    }
    mouse_grab_ = {};

    for (auto& handler : pointer_grabs_)
    {
        if (handler)
        {
            handler->cancel_grab();
        }
    }
    pointer_grabs_.clear();
    exclusive_pointer_grab_ = {};
}

void scene::begin_pointer_handlers(event& ev, float scene_x, float scene_y)
{
    exclusive_pointer_grab_ = {};
    if (!pointer_grabs_.empty())
    {
        for (auto& handler : pointer_grabs_)
        {
            if (handler)
            {
                handler->cancel_grab();
            }
        }
        pointer_grabs_.clear();
    }

    std::vector<pointer_handler_ptr> candidates;
    root_->collect_pointer_handlers(scene_x, scene_y, candidates);
    for (auto& handler : candidates)
    {
        if (!handler)
        {
            continue;
        }

        const auto result = handler->deliver(ev);
        if (result == pointer_handler::event_result::grab_passive)
        {
            handler->set_grab(pointer_handler::grab_state::passive);
            pointer_grabs_.push_back(handler);
            ev.pointer.accepted = true;
        }
        else if (result == pointer_handler::event_result::grab_exclusive)
        {
            if (request_exclusive(*handler))
            {
                pointer_grabs_.push_back(handler);
                ev.pointer.accepted = true;
            }
        }
    }
}

void scene::update_pointer_handlers(event& ev, bool releasing)
{
    std::vector<pointer_handler_ptr> survivors;

    for (auto& handler : pointer_grabs_)
    {
        if (!handler ||
            handler->grab_state_ == pointer_handler::grab_state::none)
        {
            continue;
        }

        const auto result = handler->deliver(ev);
        if (releasing || result == pointer_handler::event_result::release)
        {
            handler->release_grab();
            continue;
        }
        if (result == pointer_handler::event_result::grab_exclusive)
        {
            request_exclusive(*handler);
        }

        if (handler->grab_state_ != pointer_handler::grab_state::none)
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
    pointer_grabs_ = std::move(survivors);
    if (releasing || !exclusive_pointer_grab_ ||
        exclusive_pointer_grab_->grab_state_ ==
            pointer_handler::grab_state::none)
    {
        exclusive_pointer_grab_ = {};
    }
}

bool scene::request_exclusive(pointer_handler& candidate)
{
    auto* current = exclusive_pointer_grab_.get();
    if (!current)
    {
        candidate.set_grab(pointer_handler::grab_state::exclusive_grab);
        exclusive_pointer_grab_ = pointer_handler::tracking_from(&candidate);
        return true;
    }
    if (current == &candidate)
    {
        return true;
    }

    const bool same_type = typeid(*current) == typeid(candidate);
    const auto take_permission =
        same_type
            ? pointer_handler::can_take_over_from_handlers_of_same_type
            : pointer_handler::can_take_over_from_handlers_of_different_type;
    const auto approve_permission =
        same_type
            ? pointer_handler::approves_take_over_by_handlers_of_same_type
            : pointer_handler::approves_take_over_by_handlers_of_different_type;

    if ((*candidate.grab_permissions & take_permission) == 0 ||
        (*current->grab_permissions & approve_permission) == 0)
    {
        return false;
    }

    current->cancel_grab();
    candidate.set_grab(pointer_handler::grab_state::exclusive_grab);
    exclusive_pointer_grab_ = pointer_handler::tracking_from(&candidate);
    return true;
}

void scene::on_mouse_wheel(event& ev)
{
    const float mx = ev.wheel.position.x;
    const float my = ev.wheel.position.y;
    item* target = root_->find_mouse_target(mx, my);
    for (item* cur = target; cur && !ev.wheel.accepted; cur = cur->parent.get())
    {
        cur->on_event(ev);
    }
}

void scene::detach_subtree(item& subtree)
{
    if (belongs_to_subtree(focused_item_.get(), subtree))
    {
        item* fallback = nullptr;
        for (auto* current = subtree.parent.get(); current;
             current = current->parent.get())
        {
            if (current->focus_scope_ && current->parent &&
                current->active_focus_)
            {
                fallback = current;
                break;
            }
        }
        set_active_focus(fallback, circle::focus_reason::other);
    }

    std::vector<tracking_ptr<pointer_handler>> survivors;
    survivors.reserve(pointer_grabs_.size());
    for (auto& handler : pointer_grabs_)
    {
        if (!handler)
        {
            continue;
        }
        if (belongs_to_subtree(handler->parent_.get(), subtree))
        {
            handler->cancel_grab();
            continue;
        }
        survivors.push_back(handler);
    }
    pointer_grabs_ = std::move(survivors);

    if (exclusive_pointer_grab_ &&
        belongs_to_subtree(exclusive_pointer_grab_->parent_.get(), subtree))
    {
        exclusive_pointer_grab_->cancel_grab();
        exclusive_pointer_grab_ = {};
    }

    if (belongs_to_subtree(mouse_grab_.get(), subtree))
    {
        mouse_grab_->cancel_pointer_state();
        mouse_grab_ = {};
    }

    if (belongs_to_subtree(hovered_mouse_area_.get(), subtree))
    {
        hovered_mouse_area_->cancel_pointer_state();
        hovered_mouse_area_ = {};
        set_cursor("default");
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
    if (focused_item_.get() == target)
    {
        if (target && reason != circle::focus_reason::other)
        {
            target->focus_reason_ = reason;
        }
        return;
    }
    std::vector<item_ptr> gaining;
    for (auto* current = target; current; current = current->parent.get())
    {
        if (current == target || (current->focus_scope_ && current->parent))
        {
            gaining.push_back(item::tracking_from(current));
        }
    }
    auto losing = std::exchange(
        focused_item_, target ? item::tracking_from(target) : item_ptr{});
    // A new text-input session must receive its area even if unchanged.
    input_method_area_.reset();
    const auto is_gaining = [&gaining](const item* candidate) {
        return std::any_of(gaining.begin(), gaining.end(),
                           [candidate](const auto& entry) {
                               return entry.get() == candidate;
                           });
    };
    std::vector<item_ptr> lost;
    for (auto* current = losing.get(); current; current = current->parent.get())
    {
        if ((current == losing.get() || current->focus_scope_) &&
            current->active_focus_ && !is_gaining(current))
        {
            lost.push_back(item::tracking_from(current));
        }
    }
    for (auto& entry : lost)
    {
        if (entry)
        {
            entry->focus_reason_ = reason;
            entry->active_focus_ = false;
        }
        if (focused_item_.get() != target)
        {
            return;
        }
    }
    for (auto it = gaining.rbegin(); it != gaining.rend(); ++it)
    {
        if (*it && !(*it)->active_focus_)
        {
            (*it)->focus_reason_ = reason;
            (*it)->active_focus_ = true;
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

} // namespace circle
