#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/theme.hpp>

namespace circle {

class CIRCLE_API control : public item
{
public: /*properties*/
    property<bool> hovered{false};
    property<bool> pressed{false};
    const property<circle::focus_reason>& focus_reason{focus_reason_};

public:
    control();

    bool is_mouse_target() const override;

protected:
    circle::theme resolved_theme() const;
    bool effectively_enabled() const;
    virtual void update_implicit_size();
    void on_theme_changed() override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;
};

} // namespace circle
