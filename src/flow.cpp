#include <circle/flow.hpp>

#include <algorithm>
#include <vector>

namespace circle {

flow_item::flow_item()
{
    auto schedule = [this] { set_polish_needed(); };
    flow.value_changed().connect(schedule);
    width.value_changed().connect([this] {
        if (*width != *implicit_width)
        {
            width_constrained_ = true;
        }
        set_polish_needed();
    });
    height.value_changed().connect([this] {
        if (*height != *implicit_height)
        {
            height_constrained_ = true;
        }
        set_polish_needed();
    });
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
