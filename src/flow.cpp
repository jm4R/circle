#include <circle/flow.hpp>
#include <private/implicit_size_binding.hpp>

#include <algorithm>
#include <vector>

namespace circle {

flow_item::flow_item()
{
    width = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_width), [this] { width_constrained_ = true; });
    height = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_height), [this] { height_constrained_ = true; });

    const auto schedule = [this] { set_polish_needed(); };
    flow.value_changed().connect(schedule);
    width.value_changed().connect(schedule);
    height.value_changed().connect(schedule);
}

flow_item::~flow_item()
{
    if (!width_constrained_)
    {
        width.detach();
    }
    if (!height_constrained_)
    {
        height.detach();
    }
}

void flow_item::reposition()
{
    std::vector<item_ptr> items;
    items.reserve(children().size());
    for (const auto& child : children())
    {
        if (!child || !child->visible || *child->width <= unit{0} ||
            *child->height <= unit{0})
        {
            continue;
        }
        items.push_back(child);
    }

    unit x = *left_padding;
    unit y = *top_padding;
    unit line_extent{};
    unit widest = *left_padding;
    unit lowest = *top_padding;

    for (auto& child : items)
    {
        if (*flow == left_to_right)
        {
            if (width_constrained_ && x != *left_padding &&
                x + *child->width + *right_padding > *width)
            {
                x = *left_padding;
                y += line_extent + *spacing;
                line_extent = unit{};
            }

            place_horizontally(*child, x);
            child->y = y;
            lowest = std::max(lowest, y + *child->height);
            x += *child->width + *spacing;
            widest = std::max(widest, x - *spacing);
            line_extent = std::max(line_extent, *child->height);
        }
        else
        {
            if (height_constrained_ && y != *top_padding &&
                y + *child->height + *bottom_padding > *height)
            {
                y = *top_padding;
                x += line_extent + *spacing;
                line_extent = unit{};
            }

            place_horizontally(*child, x);
            child->y = y;
            lowest = std::max(lowest, y + *child->height);
            y += *child->height + *spacing;
            line_extent = std::max(line_extent, *child->width);
            widest = std::max(widest, x + line_extent);
        }
    }
    set_content_width(widest + *right_padding);
    set_content_height(lowest + *bottom_padding);
}

} // namespace circle
