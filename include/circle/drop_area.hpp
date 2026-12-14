#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/drag.hpp>
#include <circle/item.hpp>

#include <string>
#include <vector>

namespace circle {

class CIRCLE_API drop_area : public item
{
public:
    class drag_state
    {
    public: /*properties*/
        read_only_property<unit, drop_area> x{0};
        read_only_property<unit, drop_area> y{0};
        read_only_property<item_ptr, drop_area> source;
    };

public: /*properties*/
    property<std::vector<std::string>> keys;
    read_only_property<bool, drop_area> contains_drag{false};
    drag_state drag;

public: /*signals*/
    signal<drag_event&> entered;
    signal<> exited;
    signal<drag_event&> position_changed;
    signal<drag_event&> dropped;

private:
    bool accepts_keys(const std::vector<std::string>& offered) const;
    void track(const drag_event& event);
    bool handle_drag_enter(drag_event& event);
    void handle_drag_move(drag_event& event);
    void handle_drag_leave();
    void handle_drop(drag_event& event);

    friend class detail::drag_session;
};

} // namespace circle
