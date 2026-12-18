#include <circle/accessibility.hpp>
#include <circle/controls/popup.hpp>

#include <circle/pointer_handler.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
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

class popup_release_observer : public pointer_handler
{
public:
    popup_release_observer(item& parent,
                           std::function<void(const pointer_event&)> release)
        : pointer_handler{parent}, release_{std::move(release)}
    {
    }

protected:
    event_result handle_pointer_event(const event& ev,
                                      const handler_point&) override
    {
        if (ev.pointer.type == pointer_event_type::press &&
            ev.pointer.button == mouse_button::left)
        {
            return event_result::grab_passive;
        }
        if (ev.pointer.type == pointer_event_type::release)
        {
            if (ev.pointer.button == mouse_button::left)
            {
                release_(ev.pointer);
            }
            return event_result::release;
        }
        return event_result::grab_passive;
    }

private:
    std::function<void(const pointer_event&)> release_;
};
} // namespace

class popup_backdrop : public item
{
public:
    using item::redraw;
    explicit popup_backdrop(popup& owner) : owner_{tracking_from(&owner)}
    {
        release_observer_ = make_ptr<popup_release_observer>(
            *this, [this](const pointer_event& pointer) {
                if (!owner_ || owner_->contains_point(pointer.position.x,
                                                      pointer.position.y))
                {
                    return;
                }
                const auto policy = *owner_->close_policy;
                if ((policy & popup::close_on_release_outside) ||
                    ((policy & popup::close_on_release_outside_parent) &&
                     owner_->outside_parent(pointer.position)))
                {
                    owner_->dismiss();
                }
            });
        release_observer_->enabled = BIND(
            (owner.modal, modal), (owner.close_policy, policy),
            modal && bool(policy & (popup::close_on_release_outside |
                                    popup::close_on_release_outside_parent)));
    }

    bool is_mouse_target() const override
    {
        return owner_ && visible &&
               (*owner_->modal || (*owner_->close_policy &
                                   (popup::close_on_press_outside |
                                    popup::close_on_press_outside_parent)));
    }

    // As in Qt Quick, only a modal popup blocks hover of the content below.
    bool is_hover_target() const override
    {
        return owner_ && visible && *owner_->modal;
    }

protected:
    void draw(gfx::context ctx) override
    {
        if (owner_ && owner_->dim)
        {
            detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                                      owner_->backdrop_color());
        }
    }

    void on_event(event& ev) override
    {
        if (!owner_ || ev.type != event_type::pointer)
        {
            return;
        }
        // As in Qt Quick, only a modal popup blocks the content below it; a
        // press that closes a non-modal popup still reaches that content.
        ev.pointer.accepted = *owner_->modal;
        const auto policy = *owner_->close_policy;
        const bool outside_parent = owner_->outside_parent(ev.pointer.position);
        const bool press = ev.pointer.type == pointer_event_type::press &&
                           ((policy & popup::close_on_press_outside) ||
                            ((policy & popup::close_on_press_outside_parent) &&
                             outside_parent));
        const bool release =
            owner_->modal && ev.pointer.type == pointer_event_type::release &&
            ((policy & popup::close_on_release_outside) ||
             ((policy & popup::close_on_release_outside_parent) &&
              outside_parent));
        if (ev.pointer.button == mouse_button::left && (press || release))
        {
            owner_->dismiss();
        }
    }

private:
    tracking_ptr<popup> owner_;
    ptr<popup_release_observer> release_observer_;
};

popup::popup() : backdrop_{retain_item(make_ptr<popup_backdrop>(*this))}
{
    set_focus_scope(true);
    set_tab_fence(true);
    visible = false;
    // Qt's popup positioner moves the popup's exact center onto the rounded
    // center of its target.
    anchors.align_when_centered = false;
    popup::update_implicit_size();
    children_changed.connect([this] { observe_content(); });

    dim = BIND_EQ(modal);
    visibility_ = visible.intercept([this](change_request<bool>& request) {
        request.defer();
        set_visible(request.value());
    });
    dim.value_changed() += [this] { backdrop_->redraw(); };
    modal.value_changed().connect([this] {
        backdrop_->redraw();
        redraw();
    });
    key_pressed.connect_own([this](key_event& ev) {
        if (visible && (*close_policy & close_on_escape) &&
            ev.key == key_code::escape)
        {
            dismiss_on_escape();
            ev.accepted = true;
        }
    });
}

item* popup::single_content_child()
{
    item* single = nullptr;
    for (auto& child : children())
    {
        if (!child)
        {
            continue;
        }
        if (single)
        {
            return nullptr;
        }
        single = child.get();
    }
    return single;
}

void popup::observe_content()
{
    content_size_connections_.clear();
    if (auto* content = single_content_child())
    {
        auto update = [this] { update_implicit_size(); };
        content_size_connections_.emplace_back(
            content->implicit_width.value_changed().connect(update));
        content_size_connections_.emplace_back(
            content->implicit_height.value_changed().connect(update));
    }
    update_implicit_size();
}

void popup::update_implicit_size()
{
    auto* content = single_content_child();
    implicit_width = content ? *content->implicit_width : unit{0};
    implicit_height = content ? *content->implicit_height : unit{0};
}

popup::~popup()
{
    visibility_.reset();
}

void popup::open()
{
    set_visible(true);
}

void popup::dismiss()
{
    close();
}

void popup::dismiss_on_escape()
{
    dismiss();
}

void popup::close()
{
    set_visible(false);
}

void popup::set_visible(bool value)
{
    if (value)
    {
        if (!closing_ && (opened || entering_))
        {
            return;
        }
        if (playback_)
        {
            playback_->stop();
        }
        playback_.reset();
        const auto generation = ++transition_generation_;
        auto self = item::tracking_from(this);
        entering_ = true;
        closing_ = false;
        about_to_show();
        if (self && generation == transition_generation_)
        {
            show_popup();
            if (self && generation == transition_generation_)
            {
                run_transition(true);
            }
        }
    }
    else
    {
        if ((!visible && !opened && !entering_) || closing_)
        {
            return;
        }
        if (playback_)
        {
            playback_->stop();
        }
        playback_.reset();
        const auto generation = ++transition_generation_;
        auto self = item::tracking_from(this);
        entering_ = false;
        closing_ = true;
        about_to_hide();
        if (!self || generation != transition_generation_)
        {
            return;
        }
        opened.set(false);
        if (self && generation == transition_generation_)
        {
            run_transition(false);
        }
    }
}

void popup::run_transition(bool entering)
{
    auto self = item::tracking_from(this);
    const auto generation = transition_generation_;
    auto completed = std::make_shared<bool>(false);
    auto finished = [self, generation, completed, entering]() mutable {
        *completed = true;
        if (self && self->transition_generation_ == generation)
        {
            if (entering)
            {
                self->finish_enter();
            }
            else
            {
                self->finish_exit();
            }
        }
    };
    auto playback = play_visibility_transition(entering, std::move(finished));
    if (self && self->transition_generation_ == generation && !*completed)
    {
        self->playback_ = std::move(playback);
    }
}

std::shared_ptr<transition_playback>
    popup::play_visibility_transition(bool entering,
                                      std::function<void()> finished)
{
    if (auto value = entering ? *enter : *exit)
    {
        return value->run(*this, std::move(finished));
    }
    finished();
    return {};
}

void popup::finish_enter()
{
    playback_.reset();
    entering_ = false;
    opened.set(true);
}

void popup::finish_exit()
{
    playback_.reset();
    hide_popup();
    closing_ = false;
    closed();
}

bool popup::outside_parent(point position) const
{
    return !original_parent_ ||
           !original_parent_->contains_point(position.x, position.y);
}

void popup::open_at(float window_x, float window_y)
{
    x = window_x;
    y = window_y;
    open();
}

void popup::open_below(const item& anchor, unit gap)
{
    const auto below = anchor.map_to_scene(0, *anchor.height + gap);
    x = below.first;
    y = below.second;

    if (auto* owner = const_cast<item&>(anchor).scene())
    {
        const auto above =
            anchor.map_to_scene(0, -static_cast<float>(*height) - gap);
        if (*y + *height > *owner->height && above.second >= 0)
        {
            y = above.second;
        }
    }
    open();
}

bool popup::accepts_external_anchor_target(const item& target) const
{
    auto* owner = scene();
    return owner && owner->overlay().get() == &target;
}

void popup::show_popup()
{
    auto* owner = scene();
    const bool already_in_overlay = owner && parent() == owner->overlay().get();
    if (take_focus && owner)
    {
        auto active = owner->active_focus_item();
        if (active.get() != this)
        {
            previous_focus_ = std::move(active);
        }
    }

    attach_to_overlay();
    if (already_in_overlay)
    {
        // Closed popups stay attached. Reopening puts both the backdrop and
        // the popup above older siblings at the same z.
        auto& overlay = *owner->overlay();
        std::stable_partition(
            overlay.children_.begin(), overlay.children_.end(),
            [this](const auto& child) {
                return child.get() != this && child.get() != backdrop_.get();
            });
        overlay.paint_order_dirty_ = true;
    }
    constrain_to_window();
    backdrop_->visible = true;
    visibility_.publish(true);
    if (take_focus)
    {
        force_active_focus(circle::focus_reason::popup);
    }
}

void popup::hide_popup()
{
    auto* owner = scene();
    const bool had_active_focus =
        owner && belongs_to_subtree(owner->active_focus_item().get(), *this);
    visibility_.publish(false);
    backdrop_->visible = false;
    focus = false;
    auto previous = std::exchange(previous_focus_, {});
    if (!owner || !take_focus || !previous || !previous->scene())
    {
        return;
    }
    if (had_active_focus)
    {
        previous->force_active_focus(circle::focus_reason::popup);
        return;
    }
    // Like Qt Quick, a popup that lost focus to another popup (a dialog opened
    // from a menu item) leaves focus alone; that popup restores ours instead
    // of an item inside this now hidden popup.
    for (auto& child : owner->overlay()->children())
    {
        auto* other = dynamic_cast<popup*>(child.get());
        if (other && other != this &&
            belongs_to_subtree(other->previous_focus_.get(), *this))
        {
            other->previous_focus_ = previous;
        }
    }
}

void popup::attach_to_overlay()
{
    auto* owner = scene();
    if (!owner)
    {
        return;
    }

    if (backdrop_->parent() != owner->overlay().get())
    {
        std::size_t index = owner->overlay()->children().size();
        for (std::size_t i = 0; i < owner->overlay()->children().size(); ++i)
        {
            if (owner->overlay()->children()[i].get() == this)
            {
                index = i;
                break;
            }
        }
        owner->overlay()->insert(backdrop_, index);
        configure_backdrop(*backdrop_, *owner);
    }
    if (parent() != owner->overlay().get())
    {
        original_parent_ = parent();
        owner->overlay()->add(item::tracking_from(this));
    }
}

void popup::configure_backdrop(item& backdrop, circle::scene& owner)
{
    backdrop.anchors.fill(owner.overlay());
}

color popup::backdrop_color() const
{
    return resolved_theme().modal_scrim;
}

void popup::redraw_backdrop()
{
    backdrop_->redraw();
}

void popup::constrain_to_window()
{
    auto* owner = scene();
    if (!owner)
    {
        return;
    }
    x = std::clamp(*x, unit{0}, std::max(unit{0}, *owner->width - *width));
    y = std::clamp(*y, unit{0}, std::max(unit{0}, *owner->height - *height));
}

void popup::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                              palette.surface);
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius, palette.border_width,
                                palette.border);
}

void popup::on_theme_changed()
{
    control::on_theme_changed();
    if (opened)
    {
        attach_to_overlay();
        constrain_to_window();
    }
}

void popup::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::pane;
    if (modal)
    {
        description.states |= accessible_state::modal;
    }
}

} // namespace circle
