#pragma once

#include <circle/item.hpp>

namespace circle::detail {

// Containers keep their content in the same order in children(), where a
// repeater marks the place of the items it creates.

// Number of content items up to and including a child of the host; all of them
// when the sibling is not its child.
template <typename IsContent>
int content_index_after(const item& host, const item* sibling,
                        IsContent is_content)
{
    int index = 0;
    for (const auto& child : host.children())
    {
        if (child && is_content(*child))
        {
            ++index;
        }
        if (child && child.get() == sibling)
        {
            break;
        }
    }
    return index;
}

// Attaches content after a child of the host or, without one, before another.
inline void place_content(item& host, const item_ptr& content,
                          const item_ptr& after, const item_ptr& before)
{
    if (after && after->parent().get() == &host)
    {
        host.insert_after(after, content);
        return;
    }
    std::size_t index = 0;
    for (const auto& child : host.children())
    {
        if (child && child == before)
        {
            break;
        }
        index += child ? 1 : 0;
    }
    host.insert(content, index);
}

} // namespace circle::detail
