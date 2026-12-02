#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/theme.hpp>

namespace circle {

class CIRCLE_API control : public item
{
protected:
    property<bool> hovered_{false};
    property<bool> pressed_{false};
    property<bool> visual_focus_{false};

public: /*properties*/
    const read_only_property<bool> hovered{hovered_};
    const read_only_property<bool> pressed{pressed_};
    const read_only_property<circle::focus_reason> focus_reason{focus_reason_};
    // Active focus gained from the keyboard (Tab, Backtab or a shortcut);
    // styles draw focus indication only then.
    const read_only_property<bool> visual_focus{visual_focus_};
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
    circle::theme resolved_theme() const;
    bool effectively_enabled() const;
    virtual void update_implicit_size();
    void on_theme_changed() override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;
};

} // namespace circle
