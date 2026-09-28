#include <circle/controls/popup.hpp>

#include <circle/scene.hpp>

#include "private/control_paint.hpp"


#include <algorithm>

namespace circle {

class popup_backdrop : public item
{
public:
    explicit popup_backdrop(popup& owner) : owner_{owner} {}

    bool is_mouse_target() const override
    {
        return visible && (*owner_.modal || *owner_.close_on_press_outside);
    }

protected:
    void draw(gfx::context ctx) override
    {
        if (owner_.modal)
        {
            detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                                      owner_.resolved_theme().modal_scrim);
        }
    }

    void on_event(event& ev) override
    {
        if (ev.type != event_type::pointer ||
            ev.pointer.type != pointer_event_type::press)
        {
            return;
        }
        // A visible backdrop blocks the content below it.
        ev.pointer.accepted = true;
        if (ev.pointer.button == mouse_button::left &&
            owner_.close_on_press_outside)
        {
            owner_.close();
        }
    }

private:
    popup& owner_;
};

popup::popup() : backdrop_{make_ptr<popup_backdrop>(*this)}
{
    visible = false;
    popup::update_implicit_size();

    opened.value_changed().connect([this](bool value) {
        if (value)
            show_popup();
        else
            hide_popup();
    });
    modal.value_changed().connect([this] { redraw(); });
    key_pressed.connect([this](key_event& ev) {
        if (opened && close_on_escape && ev.key == key_code::escape)
        {
            close();
            ev.accepted = true;
        }
    });
}

void popup::update_implicit_size()
{
    implicit_width = 160;
    implicit_height = 80;
}

popup::~popup() = default;

void popup::open()
{
    if (opened)
        return;
    opened = true;
}

void popup::close()
{
    if (!opened)
        return;
    opened = false;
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
            y = above.second;
    }
    open();
}

bool popup::accepts_external_anchor_target(const item& target) const
{
    auto* owner = scene();
    return owner && owner->overlay.get() == &target;
}

void popup::show_popup()
{
    auto* owner = scene();
    if (take_focus && owner)
    {
        auto active = owner->active_focus_item();
        if (active.get() != this)
            previous_focus_ = std::move(active);
    }

    attach_to_overlay();
    constrain_to_window();
    backdrop_->visible = true;
    visible = true;
    if (take_focus)
        focus = true;
    shown();
}

void popup::hide_popup()
{
    visible = false;
    backdrop_->visible = false;
    focus = false;
    if (take_focus && previous_focus_)
        previous_focus_->focus = true;
    previous_focus_ = {};
    closed();
}

void popup::attach_to_overlay()
{
    auto* owner = scene();
    if (!owner)
        return;

    if (backdrop_->parent != owner->overlay.get())
    {
        std::size_t index = owner->overlay->children().size();
        for (std::size_t i = 0; i < owner->overlay->children().size(); ++i)
        {
            if (owner->overlay->children()[i].get() == this)
            {
                index = i;
                break;
            }
        }
        owner->overlay->insert(item::tracking_from(backdrop_.get()), index);
        backdrop_->anchors.fill(owner->overlay);
    }
    if (parent != owner->overlay.get())
        owner->overlay->add(item::tracking_from(this));
}

void popup::constrain_to_window()
{
    auto* owner = scene();
    if (!owner)
        return;
    x = std::clamp(*x, unit{0}, std::max(unit{0}, *owner->width - *width));
    y = std::clamp(*y, unit{0}, std::max(unit{0}, *owner->height - *height));
}

void popup::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                              palette.corner_radius, palette.surface);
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

} // namespace circle
