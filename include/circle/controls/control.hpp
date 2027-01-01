#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/theme.hpp>

namespace circle {

class CIRCLE_API control : public item
{
protected:
    property<bool> pressed_{false};

public: /*properties*/
    readonly_property<bool, control> hovered{false};
    const property_view<bool> pressed{pressed_};
    const property_view<circle::focus_reason> focus_reason{focus_reason_};
    // Active focus gained from the keyboard (Tab, Backtab or a shortcut);
    // styles draw focus indication only then.
    readonly_property<bool, control> visual_focus{false};
    // Tab focus sets active_focus_on_tab; click focus takes active focus on a
    // left press inside the control.
    property<circle::focus_policy> focus_policy{circle::focus_policy::no_focus};
    // When false, hovered stays false and hover passes to the items below.
    property<bool> hover_enabled{true};
    // Like Control.wheelEnabled: off by default, so the wheel reaches the
    // Flickable underneath.
    property<bool> wheel_enabled{false};

public:
    control();

    bool is_mouse_target() const override;

protected:
    void set_hovered(bool value) { hovered.set(value && *hover_enabled); }
    void set_visual_focus(bool value) { visual_focus.set(value); }
    virtual void update_implicit_size();
    void on_theme_changed() override;
    bool is_hover_target() const override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;
};

} // namespace circle
