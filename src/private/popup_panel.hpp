#pragma once

#include <circle/controls/popup.hpp>
#include <circle/flickable.hpp>

namespace circle {

// The visible part of a popup, inside a frame placed at the popup's parent.
class popup_panel : public control
{
public:
    explicit popup_panel(popup& owner);

    popup& owner() const { return *owner_; }
    using control::effectively_enabled;
    bool is_mouse_target() const override;
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override {}
    void on_theme_changed() override;
    void on_event(event& ev) override;

private:
    popup* owner_;
};

namespace detail {
// The popup shown by a direct child of a scene's overlay, if it is a popup.
popup* popup_in_overlay(const item* overlay_child);
void scroll_into_view(flickable& view, unit top, unit height);
} // namespace detail

} // namespace circle
