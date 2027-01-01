#include <circle/accessibility.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/scroll_indicator.hpp>

#include <circle/pointer_handler.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"
#include "private/popup_panel.hpp"

#include <algorithm>
#include <cmath>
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

point to_point(std::pair<float, float> value)
{
    return {value.first, value.second};
}

struct extent
{
    float position;
    float size;
};

// One axis of QQuickPopupPositioner: margins of at least zero push the popup
// inside the window, and only then, or when it always fits, is it cut there.
extent fit_to_window(extent wanted, float window, float before, float after,
                     bool always_fits)
{
    const float low = std::max(0.f, before);
    const float high = window - std::max(0.f, after);
    float start = wanted.position;
    if (before >= 0 && start < low)
    {
        start = low;
    }
    if (after >= 0 && start + wanted.size > high)
    {
        start = high - wanted.size;
    }
    float end = start + wanted.size;
    if (end <= low || start >= high)
    {
        return {start, wanted.size};
    }
    if (start < low && (before >= 0 || always_fits))
    {
        start = low;
    }
    if (end > high && (after >= 0 || always_fits))
    {
        end = high;
    }
    return {start, end - start};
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

popup_panel::popup_panel(popup& owner) : owner_{&owner}
{
    set_focus_scope(true);
    set_tab_fence(true);
    visible = false;
}

bool popup_panel::is_mouse_target() const
{
    return owner_->accepts_pointer();
}

void popup_panel::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    owner_->describe_accessibility(description);
}

void popup_panel::draw(gfx::context ctx)
{
    owner_->draw(ctx);
}

void popup_panel::on_theme_changed()
{
    control::on_theme_changed();
    owner_->on_theme_changed();
}

void popup_panel::on_event(event& ev)
{
    control::on_event(ev);
    owner_->on_panel_event(ev);
}

popup* detail::popup_in_overlay(const item* overlay_child)
{
    if (!overlay_child)
    {
        return nullptr;
    }
    for (const auto& child : overlay_child->children())
    {
        if (auto* panel = dynamic_cast<const popup_panel*>(child.get()))
        {
            return &panel->owner();
        }
    }
    return nullptr;
}

tracking_ptr<flickable> detail::make_scrolled_content(popup& owner)
{
    auto view = owner.retain_part(make_ptr<flickable>());
    view->clip = true;
    view->interactive = BIND((view->content_height, content),
                             (view->height, visible), content > visible);
    view->content_width = BIND_EQ(view->width);
    auto indicator = view->add<scroll_indicator>();
    indicator->z = 1;
    view->attached<scroll_indicator_attached>().vertical = indicator;
    owner.content_item = item_ptr{view};
    return view;
}

void detail::scroll_into_view(flickable& view, unit top, unit height)
{
    if (top < *view.content_y)
    {
        view.content_y.set_current_value(top);
    }
    else if (top + height > *view.content_y + *view.height)
    {
        view.content_y.set_current_value(top + height - *view.height);
    }
}

popup* detail::popup_of(const item* candidate)
{
    for (auto* current = candidate; current; current = current->parent().get())
    {
        if (auto* panel = dynamic_cast<const popup_panel*>(current))
        {
            return &panel->owner();
        }
    }
    return nullptr;
}

class popup_backdrop : public item
{
public:
    using item::redraw;
    explicit popup_backdrop(popup& owner) : owner_{tracking_from(&owner)}
    {
        visible = false;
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

void popup_anchors::center_in(item_ptr target)
{
    target_ = std::move(target);
    owner_.reposition();
}

popup::popup()
    : frame_{make_ptr<item>()},
      panel_{make_ptr<popup_panel>(*this)},
      x{panel_->x},
      y{panel_->y},
      width{panel_->width},
      height{panel_->height},
      implicit_width{panel_->implicit_width},
      implicit_height{panel_->implicit_height},
      opacity{panel_->opacity},
      scale{panel_->scale},
      transform_origin{panel_->transform_origin},
      z{frame_->z},
      visible{panel_->visible},
      enabled{panel_->enabled},
      clip{panel_->clip},
      active_focus{panel_->active_focus},
      padding{light_theme().horizontal_padding},
      key_pressed{panel_->key_pressed},
      key_released{panel_->key_released},
      backdrop_{make_ptr<popup_backdrop>(*this)},
      default_content_{make_ptr<item>()},
      themed_padding_{padding}
{
    frame_->width = 0;
    frame_->height = 0;
    frame_->add(panel_);
    backdrop_->z = BIND_EQ(z);
    // Assigning a size replaces these bindings, so it is never limited.
    width = BIND(implicit_width, (width_limit_, limit),
                 std::min(implicit_width, limit));
    height = BIND(implicit_height, (height_limit_, limit),
                  std::min(implicit_height, limit));

    auto moved = [this] {
        if (!positioning_)
        {
            requested_position_ = {*x, *y};
            reposition();
        }
    };
    x.value_changed().connect(moved);
    y.value_changed().connect(moved);
    auto place_again = [this] { reposition(); };
    implicit_width.value_changed().connect(place_again);
    implicit_height.value_changed().connect(place_again);
    auto resized = [this] {
        arrange();
        reposition();
    };
    width.value_changed().connect(resized);
    height.value_changed().connect(resized);
    margins.value_changed().connect(place_again);
    padding.value_changed().connect([this] { update_implicit_size(); });
    for (auto* edge :
         {&left_margin, &top_margin, &right_margin, &bottom_margin})
    {
        edge->value_changed().connect(place_again);
    }
    for (auto* edge :
         {&left_padding, &top_padding, &right_padding, &bottom_padding})
    {
        edge->value_changed().connect([this] { update_implicit_size(); });
    }
    content_item.value_changed().connect([this] { replace_content(); });
    default_content_->children_changed.connect([this] { observe_content(); });
    content_item = item_ptr{default_content_};

    dim = BIND_EQ(modal);
    visibility_ = visible.intercept([this](change_request<bool>& request) {
        request.defer();
        set_visible(request.value());
    });
    dim.value_changed() += [this] { redraw_backdrop(); };
    modal.value_changed().connect([this] {
        redraw_backdrop();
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

popup::~popup()
{
    // Children outliving a derived class must not call back into it.
    invalidate_tracking();
    content_connections_.clear();
    scene_connections_.clear();
    visibility_.reset();
    // Before the parts, so that their destruction notifies nobody.
    panel_.reset();
    frame_.reset();
}

circle::scene* popup::scene() const
{
    return parent_ ? const_cast<item&>(*parent_).scene() : nullptr;
}

void popup::set_parent(item_ptr value)
{
    if (parent_ == value)
    {
        return;
    }
    parent_scene_changed_.disconnect();
    parent_destroyed_.disconnect();
    parent_ = std::move(value);
    if (parent_)
    {
        parent_scene_changed_ =
            parent_->scene_updated_.connect([this] { update_scene(); });
        parent_destroyed_ = parent_.before_destroyed().connect([this] {
            parent_ = {};
            update_scene();
        });
    }
    update_scene();
}

item& popup::child_host() const
{
    const auto& content = *content_item;
    return content ? *content : *default_content_;
}

void popup::add(item_ptr child)
{
    child_host().add(std::move(child));
}

void popup::insert_after(const item_ptr& sibling, item_ptr child)
{
    child_host().insert_after(sibling, std::move(child));
}

void popup::own_child(ptr<item> child)
{
    child_host().own_child(std::move(child));
}

void popup::update_scene()
{
    auto* owner = scene();
    auto* overlay = owner ? owner->overlay().get() : nullptr;
    if (frame_->parent().get() == overlay)
    {
        reposition();
        return;
    }
    leave_overlay();
    if (!overlay)
    {
        return;
    }
    auto self = tracking_from(this);
    configure_backdrop(*backdrop_, *owner);
    overlay->add(backdrop_);
    overlay->add(frame_);
    if (!self || scene() != owner)
    {
        return;
    }
    auto place_again = [this] { reposition(); };
    scene_connections_.emplace_back(
        owner->width.value_changed().connect(place_again));
    scene_connections_.emplace_back(
        owner->height.value_changed().connect(place_again));
    // Notified about any ancestor of the parent, including scrolling. The
    // parent can also be a part of another popup.
    scene_connections_.emplace_back(
        owner->content_item()->visual_changed.connect(
            [this] { parent_moved(); }));
    scene_connections_.emplace_back(
        owner->overlay()->visual_changed.connect([this] { parent_moved(); }));
    reposition();
    if (self && visible && focus)
    {
        force_active_focus(circle::focus_reason::popup);
    }
}

void popup::leave_overlay()
{
    scene_connections_.clear();
    for (const item_ptr& part : {item_ptr{frame_}, item_ptr{backdrop_}})
    {
        if (auto host = part->parent())
        {
            host->detach_child(part);
        }
    }
}

void popup::parent_moved()
{
    if (positioning_ || !visible)
    {
        return;
    }
    if (!scene())
    {
        update_scene();
        return;
    }
    const std::pair corners{
        to_point(parent_->map_to_scene(0, 0)),
        to_point(parent_->map_to_scene(*parent_->width, *parent_->height))};
    if (corners != parent_corners_)
    {
        reposition();
    }
}

const item* popup::single_content_child() const
{
    const item* single = nullptr;
    for (const auto& child : default_content_->children())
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

std::pair<unit, unit> popup::content_size() const
{
    const item* content = content_item->get();
    if (content == default_content_.get())
    {
        content = single_content_child();
    }
    if (!content)
    {
        return {};
    }
    return {*content->implicit_width, *content->implicit_height};
}

void popup::replace_content()
{
    const auto next = *content_item;
    if (current_content_ && current_content_ != next)
    {
        detach_part(current_content_);
    }
    current_content_ = next;
    attach_part(next);
    observe_content();
}

void popup::observe_content()
{
    content_connections_.clear();
    const item* content = content_item->get();
    if (content == default_content_.get())
    {
        content = single_content_child();
    }
    if (content)
    {
        auto update = [this] { update_implicit_size(); };
        content_connections_.emplace_back(
            content->implicit_width.value_changed().connect(update));
        content_connections_.emplace_back(
            content->implicit_height.value_changed().connect(update));
    }
    update_implicit_size();
}

unit popup::padding_of(const property<std::optional<unit>>& edge) const
{
    return edge->value_or(*padding);
}

void popup::update_implicit_size()
{
    const auto [content_width, content_height] = content_size();
    implicit_width =
        content_width + padding_of(left_padding) + padding_of(right_padding);
    implicit_height =
        content_height + padding_of(top_padding) + padding_of(bottom_padding);
    arrange();
}

void popup::arrange()
{
    const unit left = padding_of(left_padding);
    const unit top = padding_of(top_padding);
    available_width.set(
        std::max(unit{0}, *width - left - padding_of(right_padding)));
    available_height.set(
        std::max(unit{0}, *height - top - padding_of(bottom_padding)));
    if (const auto content = *content_item)
    {
        content->x = left;
        content->y = top;
        content->width = *available_width;
        content->height = *available_height;
    }
}

void popup::reposition()
{
    if (positioning_)
    {
        reposition_again_ = true;
        return;
    }
    auto self = tracking_from(this);
    constexpr int max_rounds = 10;
    for (int round = 0; round < max_rounds; ++round)
    {
        reposition_again_ = false;
        positioning_ = true;
        if (auto* owner = scene())
        {
            parent_corners_ = {to_point(parent_->map_to_scene(0, 0)),
                               to_point(parent_->map_to_scene(
                                   *parent_->width, *parent_->height))};
            place(*owner);
        }
        else
        {
            width_limit_ = height_limit_ = unlimited;
        }
        if (!self)
        {
            return;
        }
        positioning_ = false;
        if (!reposition_again_)
        {
            return;
        }
    }
}

void popup::place(circle::scene& owner)
{
    // Undoes the limit of an implicit size; an explicit one is never limited.
    const auto unfitted = [](unit size, unit implicit, unit limit) {
        return size == std::min(implicit, limit) ? implicit : size;
    };
    const unit full_width = unfitted(*width, *implicit_width, *width_limit_);
    const auto& target = anchors.center_target();
    const bool in_overlay = target && target.get() == owner.overlay().get();
    const bool in_parent = target && target == parent_;
    point wanted;
    if (in_overlay)
    {
        wanted = {std::round(*owner.width / 2), std::round(*owner.height / 2)};
    }
    else if (in_parent)
    {
        wanted = to_point(
            parent_->map_to_scene(*parent_->width / 2, *parent_->height / 2));
    }
    else
    {
        wanted = to_point(parent_->map_to_scene(requested_position_.x,
                                                requested_position_.y));
    }
    const bool centered = in_overlay || in_parent;

    const auto margin_of = [this](const auto& edge) -> float {
        return edge->value_or(*margins);
    };
    const bool fits = always_fits_ || in_overlay;
    if (centered)
    {
        wanted.x -= full_width / 2;
    }
    const auto horizontal =
        fit_to_window({wanted.x, full_width}, *owner.width,
                      margin_of(left_margin), margin_of(right_margin), fits);
    width_limit_ = horizontal.size;
    // The height of wrapped content depends on the width.
    const unit full_height =
        unfitted(*height, *implicit_height, *height_limit_);
    if (centered)
    {
        wanted.y -= full_height / 2;
    }
    const auto vertical =
        fit_to_window({wanted.y, full_height}, *owner.height,
                      margin_of(top_margin), margin_of(bottom_margin), fits);
    height_limit_ = vertical.size;
    if (!centered && horizontal.position == wanted.x &&
        vertical.position == wanted.y)
    {
        // Avoids rounding the requested position through the scene.
        if (!animating_)
        {
            x.set_current_value(requested_position_.x);
            y.set_current_value(requested_position_.y);
        }
        frame_->x = horizontal.position - *x;
        frame_->y = vertical.position - *y;
        return;
    }
    set_scene_position({horizontal.position, vertical.position});
}

void popup::set_scene_position(point position)
{
    // A transition may be animating x or y.
    if (!animating_)
    {
        const auto local = parent_->map_to_local(position.x, position.y);
        x.set_current_value(local.first);
        y.set_current_value(local.second);
    }
    frame_->x = position.x - *x;
    frame_->y = position.y - *y;
}

void popup::set_overlay_position(point position)
{
    x.set_current_value(position.x);
    y.set_current_value(position.y);
    frame_->x = 0;
    frame_->y = 0;
}

void popup::open()
{
    set_visible(true);
}

void popup::close()
{
    set_visible(false);
}

void popup::dismiss()
{
    close();
}

void popup::dismiss_on_escape()
{
    dismiss();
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
        auto self = item::tracking_from(this);
        finish_animation();
        if (!self)
        {
            return;
        }
        const auto generation = ++transition_generation_;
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
        auto self = item::tracking_from(this);
        finish_animation();
        if (!self)
        {
            return;
        }
        const auto generation = ++transition_generation_;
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
            self->finish_animation();
            if (!self)
            {
                return;
            }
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
    animated_from_ = {requested_position_, {*x, *y}};
    animating_ = true;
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
        return value->run(*panel_, std::move(finished));
    }
    finished();
    return {};
}

void popup::finish_animation()
{
    if (!std::exchange(animating_, false))
    {
        return;
    }
    // A transition of x or y ends at the effective position it started from.
    const auto& [requested, effective] = animated_from_;
    if (*x == effective.x)
    {
        requested_position_.x = requested.x;
    }
    if (*y == effective.y)
    {
        requested_position_.y = requested.y;
    }
    reposition();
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
    return !parent_ || !parent_->contains_point(position.x, position.y);
}

void popup::open_at(float scene_x, float scene_y)
{
    std::pair<float, float> local{scene_x, scene_y};
    if (parent_)
    {
        local = parent_->map_to_local(scene_x, scene_y);
    }
    x = local.first;
    y = local.second;
    if (requested_position_.x != local.first ||
        requested_position_.y != local.second)
    {
        // The effective position already equals the new request.
        requested_position_ = {local.first, local.second};
        reposition();
    }
    open();
}

void popup::open_below(const item& anchor, unit gap)
{
    const auto below = anchor.map_to_scene(0, *anchor.height + gap);
    float top = below.second;
    if (const auto* owner = anchor.scene())
    {
        const auto above =
            anchor.map_to_scene(0, -static_cast<float>(*height) - gap);
        if (top + *height > *owner->height && above.second >= 0)
        {
            top = above.second;
        }
    }
    open_at(below.first, top);
}

void popup::raise()
{
    auto host = frame_->parent();
    if (!host)
    {
        return;
    }
    // Closed popups stay in the overlay. Reopening puts both the backdrop and
    // the panel above older siblings at the same z.
    std::stable_partition(host->children_.begin(), host->children_.end(),
                          [this](const auto& child) {
                              return child.get() != frame_.get() &&
                                     child.get() != backdrop_.get();
                          });
    host->paint_order_dirty_ = true;
}

void popup::show_popup()
{
    auto* owner = scene();
    if (focus && owner)
    {
        auto active = owner->active_focus_item();
        if (active.get() != panel_.get())
        {
            previous_focus_ = std::move(active);
        }
    }
    raise();
    reposition();
    backdrop_->visible = true;
    visibility_.publish(true);
    if (focus)
    {
        force_active_focus(circle::focus_reason::popup);
    }
}

void popup::hide_popup()
{
    auto* owner = scene();
    const bool had_active_focus =
        owner && belongs_to_subtree(owner->active_focus_item().get(), *panel_);
    visibility_.publish(false);
    backdrop_->visible = false;
    panel_->focus = false;
    auto previous = std::exchange(previous_focus_, {});
    if (!owner || !previous || !previous->scene())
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
        auto* other = detail::popup_in_overlay(child.get());
        if (other && other != this &&
            belongs_to_subtree(other->previous_focus_.get(), *panel_))
        {
            other->previous_focus_ = previous;
        }
    }
}

void popup::force_active_focus(circle::focus_reason reason)
{
    panel_->force_active_focus(reason);
}

bool popup::contains_point(float scene_x, float scene_y) const
{
    return panel_->contains_point(scene_x, scene_y);
}

std::pair<float, float> popup::map_to_scene(float local_x, float local_y) const
{
    return panel_->map_to_scene(local_x, local_y);
}

std::pair<float, float> popup::map_to_local(float scene_x, float scene_y) const
{
    return panel_->map_to_local(scene_x, scene_y);
}

void popup::attach_part(const item_ptr& part)
{
    if (part)
    {
        panel_->add(part);
    }
}

void popup::detach_part(const item_ptr& part)
{
    if (is_part(part))
    {
        static_cast<item&>(*panel_).detach_child(part);
    }
}

bool popup::is_part(const item_ptr& part) const
{
    return part && part->parent().get() == panel_.get();
}

void popup::configure_backdrop(item& backdrop, circle::scene& owner)
{
    backdrop.width = BIND((owner.width, width), width);
    backdrop.height = BIND((owner.height, height), height);
}

color popup::backdrop_color() const
{
    return resolved_theme().modal_scrim;
}

void popup::redraw_backdrop()
{
    backdrop_->redraw();
}

void popup::redraw()
{
    static_cast<item&>(*panel_).redraw();
}

void popup::order_content(const std::vector<item_ptr>& order)
{
    child_host().order_children(order);
}

void popup::set_cursor(cursor_shape value)
{
    panel_->cursor_shape = value;
}

void popup::adjust_theme(std::function<void(theme&)> adjust)
{
    panel_->adjust_theme(std::move(adjust));
}

theme popup::resolved_theme() const
{
    return panel_->resolved_theme();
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
    themed_padding_.apply(resolved_theme().horizontal_padding);
    redraw();
}

void popup::describe_accessibility(accessible_description& description) const
{
    description.role = accessible_role::pane;
    if (modal)
    {
        description.states |= accessible_state::modal;
    }
}

} // namespace circle
