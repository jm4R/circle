#pragma once

#include <circle/controls/popup.hpp>

namespace circle {

class CIRCLE_API drawer : public popup
{
public:
    enum edge_t
    {
        top_edge = 1,
        left_edge = 2,
        right_edge = 4,
        bottom_edge = 8
    };

    property<edge_t> edge{left_edge};
    property<unit> position{0};
    property<unit> drag_margin{10};
    property<bool> interactive{true};

    drawer();
    ~drawer() override;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void dismiss() override;
    void on_theme_changed() override;
    void constrain_to_window() override;
    void configure_backdrop(item& backdrop, circle::scene& owner) override;
    color backdrop_color() const override;
    std::shared_ptr<transition_playback>
        play_visibility_transition(bool entering,
                                   std::function<void()> finished) override;

private:
    class swipe_handler;

    void animate_position(unit target, std::function<void()> finished = {});
    bool can_start_swipe(point scene_position) const;
    void begin_swipe();
    void update_swipe(unit initial, unit distance);
    void end_swipe(bool open);
    unit extent() const;

    interceptor_handle<unit> position_writer_;
    scoped_connection scene_width_changed_, scene_height_changed_;
    ptr<swipe_handler> swipe_;
    ptr<number_animation> animation_;
    property<unit> animated_position_;
    std::function<void()> finish_enter_after_swipe_;
    bool dragging_{};
    bool last_horizontal_{true};
};

} // namespace circle
