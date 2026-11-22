#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/pointer_handler.hpp>

#include <cstdint>
#include <limits>

namespace circle {

class CIRCLE_API drag_axis
{
private:
    property<unit> active_value_{0};

public: /*properties*/
    property<bool> enabled{true};
    property<unit> minimum{std::numeric_limits<unit>::lowest()};
    property<unit> maximum{std::numeric_limits<unit>::max()};
    const read_only_property<unit> active_value{active_value_};

public: /*signals*/
    signal<unit> active_value_changed;

private:
    void set_active_value(unit value);

    friend class drag_handler;
};

class CIRCLE_API drag_handler : public pointer_handler
{
public:
    enum class snap_mode_t
    {
        no_snap,
        snap_auto,
        snap_when_pressed_outside_target,
        snap_always
    };

    static constexpr auto any_modifier = key_modifiers::any;

private:
    property<handler_point> centroid_;
    property<circle::point> active_translation_;

public: /*properties*/
    property<mouse_buttons> accepted_buttons{mouse_buttons::left};
    property<key_modifiers> accepted_modifiers{any_modifier};
    property<circle::point> persistent_translation;
    property<snap_mode_t> snap_mode{snap_mode_t::snap_auto};
    drag_axis x_axis;
    drag_axis y_axis;

    const read_only_property<handler_point> centroid{centroid_};
    const read_only_property<circle::point> active_translation{
        active_translation_};

public:
    explicit drag_handler(item& parent_item);

protected:
    event_result handle_pointer_event(const event& ev,
                                      const handler_point& point) override;
    void handle_grab_canceled(const handler_point& point) override;

private:
    bool accepts_press(const event& ev) const;
    circle::point pointer_in_target_space(circle::point scene) const;
    bool target_is_descendant_of_parent() const;
    bool should_snap() const;
    void begin_press(const event& ev);
    void begin_drag();
    void update_drag(const event& ev);
    void apply_drag(circle::point scene_position);
    void finish_drag(const event& ev);
    void update_persistent(circle::point value);
    void apply_external_persistent_change();
    void reset_centroid();

    circle::point press_scene_;
    circle::point drag_origin_;
    circle::point target_start_;
    circle::point persistent_start_;
    circle::point applied_persistent_;
    circle::point snap_translation_;
    handler_point pending_point_;
    mouse_button pressed_button_{};
    bool pressed_{};
    bool changing_persistent_{};
    bool dragging_{};
    bool press_was_outside_target_{};
};

} // namespace circle
