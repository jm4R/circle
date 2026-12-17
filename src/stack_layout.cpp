#include <algorithm>
#include <circle/stack_layout.hpp>
#include <limits>

namespace circle {

stack_layout::stack_layout()
{
    layout().fill_width = true;
    layout().fill_height = true;
    pages_changed_ = children_changed.connect([this] { update_pages(); });
    current_index.value_changed() += [this] {
        automatic_index_ = false;
        select_page();
    };
    width.value_changed() += [this] { set_polish_needed(); };
    height.value_changed() += [this] { set_polish_needed(); };
}

void stack_layout::update_pages()
{
    auto self = tracking_from(this);
    const auto* previous = selected_.get();
    observations_.clear();
    pages_.clear();
    for (auto& child : children())
    {
        if (!child || child.before_destroyed().pending_emission())
        {
            continue;
        }
        pages_.push_back(child);
        auto schedule = [this] { set_polish_needed(); };
        observations_.emplace_back(
            child->implicit_width.value_changed().connect(schedule));
        observations_.emplace_back(
            child->implicit_height.value_changed().connect(schedule));
        observations_.emplace_back(child->layout().changed().connect(schedule));
    }
    const int size = static_cast<int>(pages_.size());
    const auto found = std::find_if(
        pages_.begin(), pages_.end(),
        [previous](const auto& page) { return page.get() == previous; });
    const int original = *current_index;
    int index = original;
    if (previous && found != pages_.end())
    {
        index = static_cast<int>(found - pages_.begin());
    }
    else if (size == 0 || (automatic_index_ && index == -1))
    {
        index = size ? 0 : -1;
    }
    else if (*count > size && index >= size && index < *count)
    {
        index = size - 1;
    }
    count.set(size);
    if (!self || *count != size || original != *current_index)
    {
        return;
    }
    if (!current_index.has_provider() && index != *current_index)
    {
        current_index.set_current_value(index);
        if (self && size == 0)
        {
            automatic_index_ = true;
        }
    }
    else
    {
        select_page();
    }
}

void stack_layout::select_page()
{
    auto self = tracking_from(this);
    const int index = *current_index;
    selected_ = index >= 0 && index < static_cast<int>(pages_.size())
                    ? pages_[index]
                    : item_ptr{};
    const auto pages = pages_;
    set_polish_needed();
    for (auto page : pages)
    {
        if (!self || index != *current_index)
        {
            return;
        }
        if (page && page->parent() == this)
        {
            page->visible.set_current_value(page == selected_);
        }
    }
}

void stack_layout::polish()
{
    auto self = tracking_from(this);
    size preferred{}, minimum{}, target{};
    auto page = selected_;
    for (const auto& child : pages_)
    {
        if (!child)
        {
            continue;
        }
        const auto& hints = child->layout();
        auto measure = [&](unit min, unit pref, unit implicit, unit max,
                           unit available, unit& minimum_size,
                           unit& preferred_size, unit& target_size) {
            if (max < 0)
            {
                max = std::numeric_limits<unit>::max();
            }
            minimum_size = std::max(minimum_size, min);
            preferred_size =
                std::max(preferred_size,
                         std::clamp(pref < 0 ? implicit : pref, min, max));
            if (child == page)
            {
                target_size = std::clamp(available, min, max);
            }
        };
        measure(hints.effective_minimum_width(), *hints.preferred_width,
                *child->implicit_width, hints.effective_maximum_width(), *width,
                minimum.width, preferred.width, target.width);
        measure(hints.effective_minimum_height(), *hints.preferred_height,
                *child->implicit_height, hints.effective_maximum_height(),
                *height, minimum.height, preferred.height, target.height);
    }
    layout().set_derived_minimum(minimum.width, minimum.height);
    if (!self)
    {
        return;
    }
    implicit_width = preferred.width;
    if (!self)
    {
        return;
    }
    implicit_height = preferred.height;
    auto current = [&] {
        return self && page && page == selected_ && page->parent() == this;
    };
    if (current())
    {
        page->x = 0;
    }
    if (current())
    {
        page->y = 0;
    }
    if (current())
    {
        page->width = target.width;
    }
    if (current())
    {
        page->height = target.height;
    }
}

} // namespace circle
