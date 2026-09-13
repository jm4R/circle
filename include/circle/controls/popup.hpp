#pragma once

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

namespace circle {

class popup_backdrop;

class popup : public control
{
public: /*properties*/
    property<bool> opened{false};
    property<bool> modal{false};
    property<bool> close_on_escape{true};
    property<bool> close_on_press_outside{true};
    property<bool> take_focus{true};

public: /*signals*/
    signal<> shown;
    signal<> closed;

public:
    popup();
    ~popup() override;

    void open();
    void close();
    void open_at(float window_x, float window_y);
    void open_below(const item& anchor, unit gap = 2);

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;
    bool accepts_external_anchor_target(const item& target) const override;

private:
    friend class popup_backdrop;

    void show_popup();
    void hide_popup();
    void attach_to_overlay();
    void constrain_to_window();

    ptr<popup_backdrop> backdrop_;
    item_ptr previous_focus_;
};

} // namespace circle
