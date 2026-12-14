#include <circle/drag.hpp>

#include "private/drag_session.hpp"

#include <circle/scene.hpp>

namespace circle {

bool drag_event::has_text() const
{
    return mime_data.count("text/plain") != 0;
}

std::string drag_event::text() const
{
    return get_data_as_string("text/plain");
}

bool drag_event::has_html() const
{
    return mime_data.count("text/html") != 0;
}

std::string drag_event::html() const
{
    return get_data_as_string("text/html");
}

bool drag_event::has_urls() const
{
    return mime_data.count("text/uri-list") != 0;
}

std::vector<std::string> drag_event::urls() const
{
    std::vector<std::string> result;
    const auto list = get_data_as_string("text/uri-list");
    std::size_t start = 0;
    while (start < list.size())
    {
        auto end = list.find('\n', start);
        if (end == std::string::npos)
        {
            end = list.size();
        }
        auto line = list.substr(start, end - start);
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (!line.empty() && line.front() != '#')
        {
            result.push_back(std::move(line));
        }
        start = end + 1;
    }
    return result;
}

std::string drag_event::get_data_as_string(const std::string& format) const
{
    const auto found = mime_data.find(format);
    return found == mime_data.end() ? std::string{} : found->second;
}

std::vector<std::byte> drag_event::get_data(const std::string& format) const
{
    const auto found = mime_data.find(format);
    if (found == mime_data.end())
    {
        return {};
    }
    const auto* bytes =
        reinterpret_cast<const std::byte*>(found->second.data());
    return {bytes, bytes + found->second.size()};
}

void drag_event::accept()
{
    accepted = true;
}

void drag_event::accept(drop_action value)
{
    action = value;
    accepted = true;
}

void drag_event::accept_proposed_action()
{
    accept(proposed_action);
}

drag::drag(item& attachee) : attachee_{attachee}
{
    source = item::tracking_from(&attachee);
    connections_.emplace_back(
        active.value_changed().connect([this] { on_active_changed(); }));
    auto follow = [this] {
        if (*active)
        {
            update();
        }
    };
    connections_.emplace_back(attachee.x.value_changed().connect(follow));
    connections_.emplace_back(attachee.y.value_changed().connect(follow));
    connections_.emplace_back(hot_spot.value_changed().connect(follow));
    connections_.emplace_back(proposed_action.value_changed().connect(follow));
    auto restart = [this] {
        if (!*active || !session_)
        {
            return;
        }
        session_->leave();
        target.set(item_ptr{});
        update();
    };
    connections_.emplace_back(keys.value_changed().connect(restart));
    connections_.emplace_back(source.value_changed().connect(restart));
    connections_.emplace_back(
        supported_actions.value_changed().connect(restart));
}

drag::~drag()
{
    if (session_)
    {
        session_->leave();
    }
}

void drag::start()
{
    active = true;
}

void drag::start(drop_action supported)
{
    supported_actions = supported;
    active = true;
}

void drag::cancel()
{
    active = false;
}

drop_action drag::drop()
{
    if (!session_)
    {
        return drop_action::ignore;
    }
    const auto drop_target = session_->target();
    const auto result = session_->drop(hot_spot_in_scene(), make_event());
    target.set(result == drop_action::ignore ? item_ptr{}
                                             : item_ptr{drop_target});
    dropping_ = true;
    active = false;
    dropping_ = false;
    drag_finished(result);
    return result;
}

void drag::on_active_changed()
{
    if (*active)
    {
        auto* owner = attachee_.scene();
        if (!owner)
        {
            return;
        }
        if (*drag_type == automatic)
        {
            platform_drag_request request{*mime_data, *supported_actions,
                                          *proposed_action,
                                          hot_spot_in_scene()};
            if (const auto result = owner->start_platform_drag(request))
            {
                active = false;
                drag_finished(*result);
                return;
            }
        }
        session_ = std::make_unique<detail::drag_session>(*owner, &attachee_);
        update();
        return;
    }
    if (session_ && !dropping_)
    {
        session_->leave();
    }
    session_.reset();
    if (!dropping_)
    {
        target.set(item_ptr{});
    }
}

void drag::update()
{
    if (!session_)
    {
        return;
    }
    session_->move(hot_spot_in_scene(), make_event());
    target.set(session_->target());
}

drag_event drag::make_event() const
{
    drag_event event;
    event.source = *source;
    event.keys = *keys;
    event.mime_data = *mime_data;
    event.payload = *payload;
    for (const auto& [format, data] : *mime_data)
    {
        event.formats.push_back(format);
    }
    event.supported_actions = *supported_actions;
    event.proposed_action = *proposed_action;
    return event;
}

point drag::hot_spot_in_scene() const
{
    const auto [x, y] = attachee_.map_to_scene(hot_spot->x, hot_spot->y);
    return {x, y};
}

} // namespace circle
