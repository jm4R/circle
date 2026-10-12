#include <circle/drop_area.hpp>

#include <algorithm>

namespace circle {

bool drop_area::accepts_keys(const std::vector<std::string>& offered) const
{
    if (keys->empty())
    {
        return true;
    }
    return std::any_of(
        offered.begin(), offered.end(), [this](const std::string& key) {
            return std::find(keys->begin(), keys->end(), key) != keys->end();
        });
}

void drop_area::track(const drag_event& event)
{
    drag.x_ = event.x;
    drag.y_ = event.y;
    drag.source_ = event.source;
}

bool drop_area::handle_drag_enter(drag_event& event)
{
    if (!enabled || !accepts_keys(event.keys))
    {
        return false;
    }
    event.accepted = true;
    track(event);
    entered(event);
    if (!event.accepted)
    {
        drag.source_ = item_ptr{};
        return false;
    }
    contains_drag_ = true;
    return true;
}

void drop_area::handle_drag_move(drag_event& event)
{
    event.accepted = true;
    track(event);
    position_changed(event);
}

void drop_area::handle_drag_leave()
{
    contains_drag_ = false;
    drag.source_ = item_ptr{};
    exited();
}

void drop_area::handle_drop(drag_event& event)
{
    if (!contains_drag)
    {
        return;
    }
    track(event);
    dropped(event);
    contains_drag_ = false;
    drag.source_ = item_ptr{};
}

} // namespace circle
