#include <circle/window.hpp>

#include <circle/application.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/pointer_handler.hpp>

#include "private/gfx.hpp"
#include <circle/shader_effect_source.hpp>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <cassert>
#include <unordered_map>

namespace circle {

window::window(unsigned w, unsigned h)
    : width{unit(w)},
      height{unit(h)},
      screen{},
      content_item{make_ptr<window_content_item>(*this)},
      overlay{make_ptr<window_content_item>(*this)},
      scene_item_{make_ptr<window_content_item>(*this)}
{
    assert(app);

    gfx::window_init(ctx_, width, height);
    screen.refresh(ctx_.window);
    const auto background = theme->window_background;
    gfx::set_color(ctx_, background.r, background.g, background.b, background.a);
    scene_item_->width = BIND_EQ(width);
    scene_item_->height = BIND_EQ(height);
    content_item->width = BIND_EQ(width);
    content_item->height = BIND_EQ(height);
    overlay->width = BIND_EQ(width);
    overlay->height = BIND_EQ(height);
    scene_item_->add(item::tracking_from(content_item.get()));
    scene_item_->add(item::tracking_from(overlay.get()));
    width.value_changed() += [this]() {
        resized_ = true;
        request_update();
    };
    height.value_changed() += [this]() {
        resized_ = true;
        request_update();
    };
    theme.value_changed() += [this]() {
        scene_item_->notify_theme_changed();
        request_update();
    };

    app->windows_.push_back(this);
}

window::~window()
{
    app->detach_shortcuts(*this);
    app->windows_.erase(
        std::remove(app->windows_.begin(), app->windows_.end(), this),
        app->windows_.end());
    set_focus(nullptr);
    gfx::window_destroy(ctx_);
}

std::string window::renderer_name() const
{
    return gfx::renderer_name(ctx_);
}
bool window::hardware_accelerated() const
{
    return gfx::hardware_accelerated(ctx_);
}

gfx::texture window::snapshot()
{
    if (std::exchange(resized_, false))
    {
        gfx::window_resize(ctx_, width, height);
        SDL_SyncWindow(ctx_.window);
    }
    if (!gfx::begin_frame(ctx_))
    {
        return {};
    }
    scene_item_->polish_tree();
    // Offscreen capture avoids undefined reads from a swapped back buffer.
    shader_effect_source capture;
    capture.source_item = item::tracking_from(scene_item_.get());
    return capture.texture(ctx_);
}

void window::show()
{
    gfx::window_show(ctx_, true);
}

void window::request_update()
{
    dirty_ = true;
}

void window::start_text_input()
{
    SDL_StartTextInput(ctx_.window);
}

void window::stop_text_input()
{
    SDL_StopTextInput(ctx_.window);
}

void window::set_cursor(const char* cursor_name)
{
    static std::unordered_map<std::string, SDL_SystemCursor> cursor_map = {
        {"default", SDL_SYSTEM_CURSOR_DEFAULT},
        {"pointer", SDL_SYSTEM_CURSOR_POINTER},
        {"crosshair", SDL_SYSTEM_CURSOR_CROSSHAIR},
        {"wait", SDL_SYSTEM_CURSOR_WAIT},
        {"text", SDL_SYSTEM_CURSOR_TEXT},
        {"size_horizontal", SDL_SYSTEM_CURSOR_EW_RESIZE},
        {"size_vertical", SDL_SYSTEM_CURSOR_NS_RESIZE},
        {"size_all", SDL_SYSTEM_CURSOR_MOVE},
        {"hand", SDL_SYSTEM_CURSOR_POINTER},
    };

    static std::unordered_map<SDL_SystemCursor, SDL_Cursor*> cursor_cache;

    auto it = cursor_map.find(cursor_name);
    if (it == cursor_map.end())
    {
        return;
    }

    SDL_SystemCursor sys_cursor = it->second;
    SDL_Cursor* cursor = nullptr;

    auto cache_it = cursor_cache.find(sys_cursor);
    if (cache_it != cursor_cache.end())
    {
        cursor = cache_it->second;
    }
    else
    {
        cursor = SDL_CreateSystemCursor(sys_cursor);
        cursor_cache[sys_cursor] = cursor;
    }

    if (cursor)
    {
        SDL_SetCursor(cursor);
    }
}

void window::handle_event(const event& ev)
{
    if (ev.type == event_type::sdl)
    {
        switch (ev.sdl->type)
        {
        case SDL_EVENT_WINDOW_RESIZED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                on_resized(ev.sdl->window.data1, ev.sdl->window.data2);
            }
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_RESTORED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                request_update();
            }
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                screen.refresh(ctx_.window);
                request_update();
            }
            break;
        case SDL_EVENT_DISPLAY_ORIENTATION:
        case SDL_EVENT_DISPLAY_ADDED:
        case SDL_EVENT_DISPLAY_REMOVED:
        case SDL_EVENT_DISPLAY_MOVED:
        case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
            screen.refresh(ctx_.window);
            request_update();
            break;
        case SDL_EVENT_WINDOW_EXPOSED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                redraw();
            }
            break;
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_HIDDEN:
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        case SDL_EVENT_WINDOW_HIT_TEST:
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (ctx_.id == ev.sdl->motion.windowID)
            {
                on_mouse_motion(ev);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (ctx_.id == ev.sdl->button.windowID)
            {
                on_mouse_press(ev);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (ctx_.id == ev.sdl->button.windowID)
            {
                on_mouse_release(ev);
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (ctx_.id == ev.sdl->wheel.windowID)
            {
                on_mouse_wheel(ev);
            }
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (ctx_.id == ev.sdl->key.windowID)
            {
                on_key_event(ev.sdl->key);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (ctx_.id == ev.sdl->text.windowID && focused_item_)
            {
                focused_item_->on_event(ev);
            }
            break;
        }
    }
}

void window::redraw()
{
    dirty_ = false;

    if (std::exchange(resized_, false))
    {
        gfx::window_resize(ctx_, width, height);
    }
    if (!gfx::begin_frame(ctx_))
    {
        return;
    }
    const auto background = theme->window_background;
    gfx::set_color(ctx_, background.r, background.g, background.b, background.a);
    gfx::clear(ctx_);
    scene_item_->polish_tree();
    scene_item_->render(ctx_);
    gfx::flush(ctx_);
    frame_rendered();
}

void window::set_vsync(bool enabled)
{
    gfx::set_vsync(ctx_, enabled);
}

void window::render_if_dirty()
{
    if (dirty_)
    {
        redraw();
    }
}

void window::on_key_event(const SDL_KeyboardEvent& sev)
{
    key_event kev{static_cast<key_code>(sev.key),
                  static_cast<scan_code>(sev.scancode),
                  static_cast<key_modifiers>(sev.mod), sev.repeat, false};
    const bool is_down = sev.type == SDL_EVENT_KEY_DOWN;
    if (is_down && app->dispatch_shortcut(*this, kev))
    {
        return;
    }
    if (!focused_item_)
    {
        return;
    }
    item* current = focused_item_.get();
    while (current && !kev.accepted)
    {
        if (is_down)
        {
            current->key_pressed(kev);
        }
        else
        {
            current->key_released(kev);
        }
        current = current->parent ? current->parent.get() : nullptr;
    }
}

void window::on_mouse_motion(const event& ev)
{
    item* new_hover =
        scene_item_->find_mouse_target(ev.sdl->motion.x, ev.sdl->motion.y);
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

    // Update cursor based on hovered item
    const char* cursor_name = "default";
    if (new_hover)
    {
        cursor_name = new_hover->cursor.get().c_str();
    }
    set_cursor(cursor_name);
    update_pointer_handlers(ev, false);
}

void window::on_mouse_press(const event& ev)
{
    item* target =
        scene_item_->find_mouse_target(ev.sdl->button.x, ev.sdl->button.y);
    if (target)
    {
        target->on_event(ev);
        mouse_grab_ = item::tracking_from(target);
    }
    begin_pointer_handlers(ev, ev.sdl->button.x, ev.sdl->button.y);
}

void window::on_mouse_release(const event& ev)
{
    if (mouse_grab_)
    {
        mouse_grab_->on_event(ev);
        mouse_grab_ = {};
    }
    update_pointer_handlers(ev, true);
}

void window::begin_pointer_handlers(const event& ev, float scene_x,
                                    float scene_y)
{
    exclusive_pointer_grab_ = {};
    if (!pointer_grabs_.empty())
    {
        for (auto& handler : pointer_grabs_)
        {
            if (handler)
                handler->cancel_grab();
        }
        pointer_grabs_.clear();
    }

    std::vector<pointer_handler_ptr> candidates;
    scene_item_->collect_pointer_handlers(scene_x, scene_y, candidates);
    for (auto& handler : candidates)
    {
        if (!handler)
            continue;

        const auto result = handler->deliver(ev);
        if (result == pointer_handler::event_result::grab_passive)
        {
            handler->set_grab(pointer_handler::grab_state::passive);
            pointer_grabs_.push_back(handler);
        }
        else if (result ==
                 pointer_handler::event_result::grab_exclusive)
        {
            if (request_exclusive(*handler))
                pointer_grabs_.push_back(handler);
        }
    }
}

void window::update_pointer_handlers(const event& ev, bool releasing)
{
    std::vector<pointer_handler_ptr> survivors;

    for (auto& handler : pointer_grabs_)
    {
        if (!handler ||
            handler->grab_state_ == pointer_handler::grab_state::none)
            continue;

        const auto result = handler->deliver(ev);
        if (releasing ||
            result == pointer_handler::event_result::release)
        {
            handler->release_grab();
            continue;
        }
        if (result == pointer_handler::event_result::grab_exclusive)
            request_exclusive(*handler);

        if (handler->grab_state_ != pointer_handler::grab_state::none)
            survivors.push_back(handler);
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
        exclusive_pointer_grab_ = {};
}

bool window::request_exclusive(pointer_handler& candidate)
{
    auto* current = exclusive_pointer_grab_.get();
    if (!current)
    {
        candidate.set_grab(pointer_handler::grab_state::exclusive_grab);
        exclusive_pointer_grab_ =
            pointer_handler::tracking_from(&candidate);
        return true;
    }
    if (current == &candidate)
        return true;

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
        return false;

    current->cancel_grab();
    candidate.set_grab(pointer_handler::grab_state::exclusive_grab);
    exclusive_pointer_grab_ =
        pointer_handler::tracking_from(&candidate);
    return true;
}

void window::on_mouse_wheel(const event& ev)
{
    const float mx = ev.sdl->wheel.mouse_x;
    const float my = ev.sdl->wheel.mouse_y;
    item* target = scene_item_->find_mouse_target(mx, my);
    // bubble up from target through parents
    for (item* cur = target; cur; cur = cur->parent.get())
    {
        cur->on_event(ev);
    }
}

void window::on_resized(int w, int h)
{
    width = w;
    height = h;
    request_update();
}

void window::set_focus(item* new_focus)
{
    if (focused_item_.get() == new_focus)
    {
        return;
    }
    auto old = std::exchange(
        focused_item_, new_focus ? item::tracking_from(new_focus) : item_ptr{});
    if (old)
    {
        old->focus = false;
    }
    if (new_focus)
    {
        new_focus->focus = true;
    }
}

} // namespace circle
