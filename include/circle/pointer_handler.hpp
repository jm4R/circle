#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/detail/velocity_tracker.hpp>
#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>

namespace circle {

struct CIRCLE_API handler_point
{
    int id{};
    circle::point position;
    circle::point press_position;
    circle::point scene_grab_position;
    circle::point scene_position;
    circle::point scene_press_position;
    circle::point velocity;
    mouse_buttons pressed_buttons{mouse_buttons::none};
    key_modifiers modifiers{key_modifiers::none};
    float pressure{};
    float rotation{};

    bool operator==(const handler_point& other) const;
};

enum class grab_transition
{
    grab_exclusive,
    ungrab_exclusive,
    cancel_grab_exclusive,
    grab_passive,
    ungrab_passive,
    cancel_grab_passive
};

class CIRCLE_API pointer_handler : public object
{
public:
    enum grab_permission : std::uint32_t
    {
        take_over_forbidden = 0,
        can_take_over_from_handlers_of_same_type = 1U << 0U,
        can_take_over_from_handlers_of_different_type = 1U << 1U,
        can_take_over_from_items = 1U << 2U,
        can_take_over_from_anything =
            can_take_over_from_handlers_of_same_type |
            can_take_over_from_handlers_of_different_type |
            can_take_over_from_items,
        approves_take_over_by_handlers_of_same_type = 1U << 3U,
        approves_take_over_by_handlers_of_different_type = 1U << 4U,
        approves_take_over_by_items = 1U << 5U,
        approves_cancellation = 1U << 6U,
        approves_take_over_by_anything =
            approves_take_over_by_handlers_of_same_type |
            approves_take_over_by_handlers_of_different_type |
            approves_take_over_by_items | approves_cancellation
    };

private:
    item_ptr parent_;
    property<bool> active_{false};

public: /*properties*/
    const item_ptr& parent{parent_};
    property<item_ptr> target;
    property<int> drag_threshold{10};
    property<bool> enabled{true};
    property<std::uint32_t> grab_permissions{
        can_take_over_from_items |
        can_take_over_from_handlers_of_different_type |
        approves_take_over_by_anything};
    property<unit> margin{0};
    const read_only_property<bool> active{active_};

public: /*signals*/
    signal<const handler_point&> canceled;
    signal<grab_transition, const handler_point&> grab_changed;

public:
    explicit pointer_handler(item& parent_item);
    ~pointer_handler() override;

protected:
    enum class event_result
    {
        ignore,
        grab_passive,
        grab_exclusive,
        release
    };

    handler_point make_point(const event& ev) const;
    bool parent_contains(circle::point scene_position) const;
    // The event timestamp, or the steady clock when the host gave none.
    static std::uint64_t event_time(std::uint64_t timestamp);
    handler_point make_point(const event& ev, circle::point scene_press) const;
    void remember_point(const handler_point& value) { last_point_ = value; }
    virtual event_result handle_pointer_event(const event& ev,
                                              const handler_point& point) = 0;
    virtual void handle_grab_canceled(const handler_point&) {}

private:
    enum class grab_state
    {
        none,
        passive,
        exclusive_grab
    };

    bool effectively_enabled() const;
    bool accepts_initial_point(float scene_x, float scene_y) const;
    event_result deliver(const event& ev);
    void set_grab(grab_state state);
    void release_grab();
    void cancel_grab();

    grab_state grab_state_{grab_state::none};
    bool retained_passive_{};
    std::uint64_t grab_generation_{};
    handler_point last_point_;
    detail::velocity_tracker velocity_;

    friend class item;
    friend class scene;
};

using pointer_handler_ptr = tracking_ptr<pointer_handler>;

} // namespace circle
