#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/theme.hpp>

namespace circle {

class CIRCLE_API control : public item
{
protected:
    property<bool> pressed_{false};

public: /*properties*/
    read_only_property<bool, control> hovered{false};
    const property_view<bool> pressed{pressed_};
    const property_view<circle::focus_reason> focus_reason{focus_reason_};
    // Active focus gained from the keyboard (Tab, Backtab or a shortcut);
    // styles draw focus indication only then.
    read_only_property<bool, control> visual_focus{false};
    // Tab focus sets active_focus_on_tab; click focus takes active focus on a
    // left press inside the control.
    property<circle::focus_policy> focus_policy{circle::focus_policy::no_focus};
    // Like Control.wheelEnabled: off by default, so the wheel reaches the
    // Flickable underneath.
    property<bool> wheel_enabled{false};

public:
    control();

    bool is_mouse_target() const override;

protected:
    void set_hovered(bool value) { hovered.set(value); }
    void set_visual_focus(bool value) { visual_focus.set(value); }
    circle::theme resolved_theme() const;
    bool effectively_enabled() const;
    virtual void update_implicit_size();
    void on_theme_changed() override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;
};

} // namespace circle
