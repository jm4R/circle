#include "private/drag_session.hpp"

#include <circle/scene.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

namespace circle::detail {

drag_session::drag_session(scene& owner, const item* excluded)
    : owner_{owner}, excluded_{excluded}
{
}

void drag_session::move(point scene_position, const drag_event& prototype)
{
    const auto areas = drop_areas_at(scene_position);
    const bool target_under_point =
        target_ &&
        std::find(areas.begin(), areas.end(), target_) != areas.end();
    if (!target_under_point)
    {
        leave();
    }

    for (auto area : areas)
    {
        if (!area)
        {
            continue;
        }
        auto event = make_local_event(*area, scene_position, prototype);
        if (area == target_)
        {
            area->handle_drag_move(event);
            return;
        }
        if (area->handle_drag_enter(event))
        {
            leave();
            target_ = area;
            return;
        }
    }
}

drop_action drag_session::drop(point scene_position,
                               const drag_event& prototype)
{
    if (!target_)
    {
        return drop_action::ignore;
    }
    auto area = std::exchange(target_, {});
    auto event = make_local_event(*area, scene_position, prototype);
    area->handle_drop(event);
    return event.accepted ? event.action : drop_action::ignore;
}

void drag_session::leave()
{
    if (auto area = std::exchange(target_, {}))
    {
        area->handle_drag_leave();
    }
}

item_ptr drag_session::target() const
{
    return target_;
}

std::vector<tracking_ptr<drop_area>>
    drag_session::drop_areas_at(point position) const
{
    std::vector<item_ptr> found;
    for (item* layer : {static_cast<item*>(owner_.overlay.get()),
                        static_cast<item*>(owner_.content_item.get())})
    {
        layer->collect_items_at(position.x, position.y, found);
    }

    std::vector<tracking_ptr<drop_area>> areas;
    for (auto& candidate : found)
    {
        if (!candidate || excluded(*candidate))
        {
            continue;
        }
        if (auto* area = dynamic_cast<drop_area*>(candidate.get()))
        {
            areas.push_back(item::tracking_from(area));
        }
    }
    return areas;
}

bool drag_session::excluded(const item& candidate) const
{
    for (const item* current = &candidate; current;
         current = current->parent.get())
    {
        if (current == excluded_)
        {
            return true;
        }
    }
    return false;
}

external_drop::external_drop(scene& owner) : session_{owner, nullptr} {}

void external_drop::move(point position)
{
    position_ = position;
    session_.move(position_, prototype());
}

void external_drop::add_file(const std::string& path, point position)
{
    position_ = position;
    data_["text/uri-list"] += file_url(path) + "\r\n";
}

void external_drop::add_text(const std::string& text, point position)
{
    position_ = position;
    data_["text/plain"] = text;
}

void external_drop::finish()
{
    if (data_.empty())
    {
        session_.leave();
        return;
    }
    const auto event = prototype();
    session_.move(position_, event);
    session_.drop(position_, event);
}

drag_event external_drop::prototype() const
{
    drag_event event;
    event.mime_data = data_;
    for (const auto& [format, data] : data_)
    {
        event.formats.push_back(format);
    }
    event.keys = event.formats;
    event.supported_actions = drop_action::copy;
    event.proposed_action = drop_action::copy;
    return event;
}

std::string file_url(const std::string& path)
{
    std::string normalized = path;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    std::string url = "file://";
    if (normalized.empty() || normalized.front() != '/')
    {
        url += '/';
    }
    constexpr char hex[] = "0123456789ABCDEF";
    for (const unsigned char character : normalized)
    {
        if (std::isalnum(character) || std::strchr("-._~/:", character))
        {
            url += static_cast<char>(character);
        }
        else
        {
            url += '%';
            url += hex[character >> 4];
            url += hex[character & 0x0f];
        }
    }
    return url;
}

drag_event make_local_event(const item& receiver, point scene_position,
                            const drag_event& prototype)
{
    auto event = prototype;
    const auto local =
        receiver.map_to_local(scene_position.x, scene_position.y);
    event.x = local.first;
    event.y = local.second;
    event.accepted = false;
    event.action = event.proposed_action;
    return event;
}

} // namespace circle::detail
