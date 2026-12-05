#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/transition.hpp>

#include <vector>

namespace circle {

class popup_backdrop;

class CIRCLE_API popup : public control
{
public: /*properties*/
    enum close_policy_flag : unsigned
    {
        no_auto_close = 0,
        close_on_press_outside = 1,
        close_on_press_outside_parent = 2,
        close_on_release_outside = 4,
        close_on_release_outside_parent = 8,
        close_on_escape = 16
    };

private:
    property<bool> opened_{false};

public:
    const read_only_property<bool> opened{opened_};
    property<bool> modal{false};
    property<bool> dim{false};
    property<unsigned> close_policy{close_on_escape | close_on_press_outside};
    property<tracking_ptr<transition>> enter;
    property<tracking_ptr<transition>> exit;
    property<bool> take_focus{true};

public: /*signals*/
    signal<> closed;
    signal<> about_to_show;
    signal<> about_to_hide;

public:
    popup();
    ~popup() override;

    void describe_accessibility(
        accessible_description& description) const override;

    void open();
    void close();
    void open_at(float window_x, float window_y);
    void open_below(const item& anchor, unit gap = 2);

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    virtual void set_visible(bool value);
    void on_theme_changed() override;
    bool accepts_external_anchor_target(const item& target) const override;
    // Closing through close_policy (Escape or an outside press/release).
    virtual void dismiss();
    virtual void dismiss_on_escape();
    virtual bool outside_parent(point position) const;
    virtual void constrain_to_window();
    virtual void configure_backdrop(item& backdrop, circle::scene& owner);
    virtual color backdrop_color() const;
    void redraw_backdrop();
    // Like the content item of a QML Popup, a single child provides the
    // content size; with no or several children it is zero.
    item* single_content_child();
    virtual std::shared_ptr<transition_playback>
        play_visibility_transition(bool entering,
                                   std::function<void()> finished);

private:
    friend class popup_backdrop;

    void show_popup();
    void hide_popup();
    void attach_to_overlay();
    void finish_enter();
    void finish_exit();
    void run_transition(bool entering);
    void observe_content();

    ptr<popup_backdrop> backdrop_;
    item_ptr previous_focus_;
    item_ptr original_parent_;
    std::shared_ptr<transition_playback> playback_;
    bool entering_{}, closing_{};
    interceptor_handle<bool> visibility_;
    std::vector<scoped_connection> content_size_connections_;
    std::uint64_t transition_generation_{};
};

} // namespace circle
