#include <circle/drop_area.hpp>
#include <circle/utils/utf8.hpp>

#include <algorithm>

namespace circle {

namespace {

bool matches_key(const std::string& pattern, const std::string& key)
{
    if (pattern.find('*') == std::string::npos)
    {
        return pattern == key;
    }

    std::size_t pattern_pos = 0;
    std::size_t key_pos = 0;
    std::size_t after_wildcard = std::string::npos;
    std::size_t wildcard_end = 0;
    const auto advance = [&key](std::size_t pos) {
        return std::max(pos + 1, utf8::next_codepoint(key, pos));
    };
    // Qt Quick's '*' matches one or more characters on the same line.
    while (key_pos < key.size())
    {
        if (pattern_pos < pattern.size() && pattern[pattern_pos] == '*' &&
            key[key_pos] != '\n')
        {
            after_wildcard = ++pattern_pos;
            wildcard_end = key_pos = advance(key_pos);
        }
        else if (pattern_pos < pattern.size() && pattern[pattern_pos] != '*' &&
                 pattern[pattern_pos] == key[key_pos])
        {
            ++pattern_pos;
            ++key_pos;
        }
        else if (after_wildcard != std::string::npos &&
                 wildcard_end < key.size() && key[wildcard_end] != '\n')
        {
            wildcard_end = advance(wildcard_end);
            key_pos = wildcard_end;
            pattern_pos = after_wildcard;
        }
        else
        {
            return false;
        }
    }
    return pattern_pos == pattern.size();
}

} // namespace

bool drop_area::accepts_keys(const std::vector<std::string>& offered) const
{
    if (keys->empty())
    {
        return true;
    }
    return std::any_of(
        offered.begin(), offered.end(), [this](const std::string& key) {
            return std::any_of(keys->begin(), keys->end(),
                               [&key](const std::string& pattern) {
                                   return matches_key(pattern, key);
                               });
        });
}

void drop_area::track(const drag_event& event)
{
    drag.x.set(event.x);
    drag.y.set(event.y);
    drag.source.set(event.source);
}

bool drop_area::handle_drag_enter(drag_event& event)
{
    for (const item* ancestor = this; ancestor;
         ancestor = ancestor->parent().get())
    {
        if (!ancestor->enabled)
        {
            return false;
        }
    }
    if (!accepts_keys(event.keys))
    {
        return false;
    }
    event.accepted = true;
    track(event);
    entered(event);
    if (!event.accepted)
    {
        drag.source.set(item_ptr{});
        return false;
    }
    contains_drag.set(true);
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
    contains_drag.set(false);
    drag.source.set(item_ptr{});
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
    contains_drag.set(false);
    drag.source.set(item_ptr{});
}

} // namespace circle
