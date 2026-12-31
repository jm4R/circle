#include <circle/accessibility.hpp>
#include <circle/controls/tool_tip.hpp>

#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include "private/control_paint.hpp"
#include "private/popup_panel.hpp"

#include <algorithm>

namespace circle {

namespace {
class shared_tool_tip : public tool_tip
{
public:
    item_ptr owner;
};
} // namespace

tool_tip_attached::tool_tip_attached(item& owner)
    : owner_{item::tracking_from(&owner)}
{
    visibility_ = visible.intercept([this](change_request<bool>& request) {
        request.defer();
        requested_visible_ = request.value();
        update();
    });
    text.value_changed() += [this] {
        if (visible && shared_ && owner_ &&
            static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
        {
            shared_->text = *text;
            shared_->reposition_attached(*owner_);
        }
    };
    delay.value_changed() += [this] {
        if (visible && shared_ &&
            static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
        {
            shared_->delay = *delay;
        }
    };
    timeout.value_changed() += [this] {
        if (visible && shared_ &&
            static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
        {
            shared_->timeout = *timeout;
        }
    };
    owner_changed_ = owner.visual_changed.connect([this] {
        if (requested_visible_)
        {
            if (shared_ && shared_->scene() == owner_->scene() &&
                static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
            {
                shared_->reposition_attached(*owner_);
            }
            else
            {
                update();
            }
        }
    });
    visibility_changed_ =
        owner.visible.value_changed().connect([this](bool value) {
            if (!value)
            {
                hide();
            }
        });
}

tool_tip_attached::~tool_tip_attached()
{
    shared_visibility_.disconnect();
    visibility_.reset();
    if (shared_ &&
        static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
    {
        shared_->hide();
    }
}

void tool_tip_attached::show(std::string value, int duration)
{
    if (!owner_ || !owner_->scene() || !owner_->visible)
    {
        return;
    }
    requested_visible_ = true;
    if (shared_ && shared_->scene() != owner_->scene() &&
        static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
    {
        shared_visibility_.disconnect();
        shared_->hide();
    }
    auto* owner_scene = owner_->scene();
    shared_tool_tip* shared = nullptr;
    for (const auto& child : owner_scene->overlay()->children())
    {
        if ((shared = dynamic_cast<shared_tool_tip*>(
                 detail::popup_in_overlay(child.get()))))
        {
            break;
        }
    }
    if (!shared)
    {
        shared = owner_scene->overlay()->add<shared_tool_tip>().get();
    }
    auto previous_owner = shared->owner;
    auto owner = owner_;
    auto active_tip = item::tracking_from(shared);
    shared->owner = owner;
    shared_ = active_tip;
    shared_visibility_.disconnect();
    shared_visibility_ =
        shared->visible.value_changed().connect([this](bool value) {
            if (!shared_ ||
                static_cast<shared_tool_tip*>(shared_.get())->owner != owner_)
            {
                return;
            }
            if (!value)
            {
                requested_visible_ = false;
            }
            visibility_.publish(value);
        });
    // An open shared tip moves to the new owner without a second show delay.
    if (previous_owner && previous_owner != owner)
    {
        auto& previous = previous_owner->attached<tool_tip_attached>();
        previous.requested_visible_ = false;
        previous.shared_visibility_.disconnect();
        previous.visibility_.publish(false);
        if (!owner || !active_tip || shared_ != active_tip ||
            active_tip->owner != owner || !requested_visible_)
        {
            return;
        }
    }
    shared->delay = *delay;
    shared->timeout = duration >= 0 ? duration : *timeout;
    shared->show_attached(std::move(value), *owner_);
    visibility_.publish(*shared->visible);
}

void tool_tip_attached::hide()
{
    requested_visible_ = false;
    if (shared_ &&
        static_cast<shared_tool_tip*>(shared_.get())->owner == owner_)
    {
        shared_->hide();
        visibility_.publish(*shared_->visible);
    }
    else
    {
        visibility_.publish(false);
    }
}

void tool_tip_attached::update()
{
    if (requested_visible_)
    {
        show(*text);
    }
    else
    {
        hide();
    }
}

tool_tip::tool_tip()
{
    close_policy = popup::no_auto_close;
    margins = 6;
    label_ = retain_part(make_ptr<text_item>());
    label_->wrap_mode = text_item::wrap;
    label_->vertical_alignment = text_item::align_vcenter;
    content_item = item_ptr{label_};
    text.value_changed().connect([this] {
        // The label wraps at its width, so the size comes first.
        update_implicit_size();
        label_->text = *text;
    });
    timeout.value_changed().connect([this] {
        if (hide_timer_)
        {
            hide_timer_->stop();
            if (opened && *timeout > 0)
            {
                hide_timer_->interval = *timeout;
                hide_timer_->restart();
            }
        }
    });
    opened.value_changed().connect([this](bool value) {
        if (value)
        {
            ensure_timers();
            if (hide_timer_ && *timeout > 0)
            {
                hide_timer_->interval = *timeout;
                hide_timer_->restart();
            }
        }
        else if (hide_timer_)
        {
            hide_timer_->stop();
        }
    });
    update_implicit_size();
}

tool_tip::~tool_tip() = default;

void tool_tip::show(std::string value, int duration)
{
    if (duration >= 0)
    {
        timeout = duration;
    }
    show_at(std::move(value), *x, *y);
}

void tool_tip::show_at(std::string value, float window_x, float window_y)
{
    text = std::move(value);
    pending_x_ = window_x;
    pending_y_ = window_y;
    schedule_show();
}

void tool_tip::set_visible(bool value)
{
    if (value)
    {
        pending_x_ = *x;
        pending_y_ = *y;
        schedule_show();
    }
    else
    {
        if (show_timer_)
        {
            show_timer_->stop();
        }
        if (hide_timer_)
        {
            hide_timer_->stop();
        }
        popup::set_visible(false);
    }
}

void tool_tip::schedule_show()
{
    ensure_timers();
    if (show_timer_)
    {
        show_timer_->stop();
    }
    if (visible)
    {
        show_pending();
        return;
    }
    if (hide_timer_)
    {
        hide_timer_->stop();
    }
    if (show_timer_ && *delay > 0)
    {
        show_timer_->interval = *delay;
        show_timer_->restart();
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

void tool_tip::reposition_below(const item& anchor, unit gap)
{
    const auto point = anchor.map_to_scene(0, *anchor.height + gap);
    pending_x_ = point.first;
    pending_y_ = point.second;
    if (visible)
    {
        x = pending_x_;
        y = pending_y_;
    }
}

// Qt Quick Controls centers an attached ToolTip above its parent, flips it
// below when it does not fit and keeps it within the window margins.
std::pair<float, float> tool_tip::attached_position(const item& anchor) const
{
    constexpr float spacing = 3;
    constexpr float margin = 6;
    const auto origin = anchor.map_to_scene(0, 0);
    const float tip_width = *width;
    const float tip_height = *height;
    float tip_x = origin.first + (*anchor.width - tip_width) / 2;
    float tip_y = origin.second - tip_height - spacing;
    auto* owner = const_cast<item&>(anchor).scene();
    if (!owner)
    {
        return {tip_x, tip_y};
    }
    const float below_y = origin.second + *anchor.height + spacing;
    if (tip_y < margin && below_y + tip_height <= *owner->height - margin)
    {
        tip_y = below_y;
    }
    tip_x = std::clamp(tip_x, margin,
                       std::max(margin, *owner->width - tip_width - margin));
    tip_y = std::clamp(tip_y, margin,
                       std::max(margin, *owner->height - tip_height - margin));
    return {tip_x, tip_y};
}

void tool_tip::show_attached(std::string value, const item& anchor)
{
    text = std::move(value);
    const auto position = attached_position(anchor);
    show_at(*text, position.first, position.second);
}

void tool_tip::reposition_attached(const item& anchor)
{
    const auto position = attached_position(anchor);
    pending_x_ = position.first;
    pending_y_ = position.second;
    if (visible)
    {
        x = pending_x_;
        y = pending_y_;
    }
}

void tool_tip::hide()
{
    close();
}

void tool_tip::ensure_timers()
{
    auto* owner_scene = scene();
    if (!owner_scene || show_timer_)
    {
        return;
    }
    show_timer_ = make_ptr<timer>(owner_scene->runtime_service());
    hide_timer_ = make_ptr<timer>(owner_scene->runtime_service());
    show_timer_->triggered.connect([this] { show_pending(); });
    hide_timer_->triggered.connect([this] { close(); });
}

void tool_tip::show_pending()
{
    x = pending_x_;
    y = pending_y_;
    popup::set_visible(true);
}

void tool_tip::update_implicit_size()
{
    if (!label_)
    {
        return;
    }
    const auto palette = resolved_theme();
    implicit_width = std::max(
        unit{32}, detail::measure_text_width(*text, palette) +
                      padding_of(left_padding) + padding_of(right_padding));
    const unit line = detail::measure_text_height({}, palette);
    implicit_height = palette.small_control_height + 4 +
                      std::max(unit{0}, *label_->implicit_height - line);
    arrange();
}

void tool_tip::arrange()
{
    popup::arrange();
    // Text is centered in the whole height, so only its sides are padded.
    label_->y = 0;
    label_->height = *height;
}

void tool_tip::on_theme_changed()
{
    popup::on_theme_changed();
    update_implicit_size();
    const auto palette = resolved_theme();
    label_->font.pixel_size = palette.control_font_size;
    label_->font.family = palette.control_font_family;
    label_->font.weight = palette.control_font_weight;
    label_->color = palette.foreground;
}

void tool_tip::describe_accessibility(accessible_description& description) const
{
    popup::describe_accessibility(description);
    description.role = accessible_role::tool_tip;
    description.name = *text;
}

} // namespace circle
