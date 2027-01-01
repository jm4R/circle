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

// Index of a child among the live children of the host, or their number.
inline std::size_t child_index_of(const item& host, const item* wanted)
{
    std::size_t index = 0;
    for (const auto& child : host.children())
    {
        if (child && child.get() == wanted)
        {
            break;
        }
        index += child ? 1 : 0;
    }
    return index;
}

} // namespace circle::detail
