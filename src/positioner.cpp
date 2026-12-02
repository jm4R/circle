#include <circle/positioner.hpp>

#include <algorithm>

namespace circle {

positioner::positioner()
{
    left_padding = BIND_EQ(padding);
    right_padding = BIND_EQ(padding);
    top_padding = BIND_EQ(padding);
    bottom_padding = BIND_EQ(padding);

    auto schedule = [this] {
        // The moves we perform in reposition() are not a reason to reposition
        // again; without this every layout pass would arm a redundant one.
        if (!repositioning_)
        {
            set_polish_needed();
        }
    };
    width.value_changed().connect([this, schedule] {
        if (mirrored())
        {
            schedule();
        }
    });
    children_changed.connect(schedule);
    child_visibility_changed.connect(schedule);
    child_geometry_changed.connect(schedule);
    spacing.value_changed().connect(schedule);
    top_padding.value_changed().connect(schedule);
    left_padding.value_changed().connect(schedule);
    right_padding.value_changed().connect(schedule);
    bottom_padding.value_changed().connect(schedule);
    layout_direction.value_changed().connect(schedule);
}

void positioner::place_horizontally(item& child, unit x)
{
    child.x = mirrored()
                  ? *width - (x - *left_padding + *right_padding) - *child.width
                  : x;
}

void positioner::apply_cross_padding(item& child, unit padding, bool horizontal)
{
    const auto found = applied_cross_padding_.find(&child);
    const unit previous =
        found == applied_cross_padding_.end() ? unit{0} : found->second;
    applied_cross_padding_[&child] = padding;
    if (padding == previous)
    {
        return;
    }
    auto& coordinate = horizontal ? child.x : child.y;
    coordinate = *coordinate + padding - previous;
}

void positioner::run_transitions(
    const std::vector<std::pair<item_ptr, rect>>& before)
{
    std::vector<child_state> current;
    const bool populating = !populated_;
    populated_ = true;
    for (auto child : children())
    {
        if (!child || !takes_part(*child))
        {
            continue;
        }
        const auto known =
            std::find_if(positioned_.begin(), positioned_.end(),
                         [&child](const child_state& state) {
                             return state.child.get() == child.get();
                         });
        child_state state{child, {}};
        if (known != positioned_.end())
        {
            state.playback = std::move(known->playback);
        }
        const auto previous = std::find_if(
            before.begin(), before.end(), [&child](const auto& entry) {
                return entry.first.get() == child.get();
            });
        tracking_ptr<transition> spec;
        std::optional<rect> origin;
        if (known == positioned_.end())
        {
            spec = populating ? *populate_transition : *add_transition;
        }
        else if (previous != before.end() && (previous->second.x != *child->x ||
                                              previous->second.y != *child->y))
        {
            spec = *move_transition;
            origin = previous->second;
        }
        if (spec && *spec->enabled && scene())
        {
            if (state.playback)
            {
                state.playback->stop();
            }
            state.playback = spec->run(*child, {}, origin);
        }
        current.push_back(std::move(state));
    }
    positioned_ = std::move(current);
}

void positioner::force_layout()
{
    ensure_polished();
}

void positioner::polish()
{
    std::vector<std::pair<item_ptr, rect>> before;
    for (auto& child : children())
    {
        if (child)
        {
            const bool participating = takes_part(*child);
            child->positioner_cull_parent_ =
                participating ? item_ptr{} : item_ptr{tracking_from(this)};
            if (!participating)
            {
                continue;
            }
            before.emplace_back(child, rect{*child->x, *child->y, *child->width,
                                            *child->height});
        }
    }
    std::map<const item*, unit> still_children;
    for (const auto& child : children())
    {
        const auto found = applied_cross_padding_.find(child.get());
        if (found != applied_cross_padding_.end())
        {
            still_children.insert(*found);
        }
    }
    applied_cross_padding_ = std::move(still_children);
    repositioning_ = true;
    content_width_.reset();
    content_height_.reset();
    reposition();
    repositioning_ = false;
    run_transitions(before);

    // Outside the guard on purpose: growing changes our own size, and children
    // anchored to us legitimately need another pass because of it.
    implicit_width = content_width_
                         ? *content_width_
                         : std::max(*left_padding + *right_padding,
                                    *children_width + *right_padding);
    implicit_height = content_height_
                          ? *content_height_
                          : std::max(*top_padding + *bottom_padding,
                                     *children_height + *bottom_padding);
    positioning_complete();
}

} // namespace circle
