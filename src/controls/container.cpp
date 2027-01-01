#include <circle/controls/container.hpp>

#include "private/content_order.hpp"

#include <algorithm>

namespace circle {

container::container()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    current_index.value_changed() += [this](int value) {
        repair_current_index(value);
        publish_state();
    };
}

void container::add_item(item_ptr content)
{
    insert_item(static_cast<int>(items_.size()), std::move(content));
}

void container::insert_item(int index, item_ptr content)
{
    if (!content || content.get() == this)
    {
        return;
    }
    const int existing = index_of(content.get());
    if (existing >= 0)
    {
        move_item(existing, index);
        return;
    }
    insert_entry(index, std::move(content), false);
}

void container::own_child(ptr<item> child)
{
    if (child->creates_siblings())
    {
        control::own_child(std::move(child));
        return;
    }
    insert_owned(static_cast<int>(items_.size()), std::move(child));
}

void container::insert(item_ptr content, std::size_t index)
{
    const int position = static_cast<int>(std::min(index, items_.size()));
    if (content && content->creates_siblings())
    {
        place_child(content, item_at(position - 1), item_at(position));
        return;
    }
    insert_item(position, std::move(content));
}

void container::place_child(const item_ptr& child, const item_ptr& after,
                            const item_ptr& before)
{
    if (after && after->parent() == this)
    {
        insert_child_after(after, child);
        return;
    }
    insert_child(child, detail::child_index_of(*this, before.get()));
}

void container::insert_after(const item_ptr& sibling, item_ptr content)
{
    if (!content || content == sibling || content.get() == this)
    {
        return;
    }
    if (content->creates_siblings())
    {
        insert_child_after(sibling, std::move(content));
        return;
    }
    const auto position = [&] {
        return detail::content_index_after(
            *this, sibling.get(),
            [this](const item& child) { return index_of(&child) >= 0; });
    };
    if (const int existing = index_of(content.get()); existing >= 0)
    {
        const int index = position();
        move_item(existing, existing < index ? index - 1 : index);
        return;
    }
    insert_entry(position(), std::move(content), false, sibling);
}

void container::insert_owned(int index, ptr<item> owned)
{
    insert_entry(index, retain_item(std::move(owned)), true);
}

void container::insert_entry(int index, item_ptr content, bool owned,
                             item_ptr after)
{
    index = std::clamp(index, 0, static_cast<int>(items_.size()));
    entry added;
    added.content = content;
    added.owned = owned;
    added.destroyed = content.before_destroyed().connect([this, content] {
        auto found = std::ranges::find_if(items_, [&](const entry& candidate) {
            return candidate.content.owner_equal(content);
        });
        if (found != items_.end())
        {
            erase_entry(static_cast<std::size_t>(found - items_.begin()));
        }
    });
    const int previous_current = *current_index;
    if (!after && index > 0)
    {
        after = item_at(index - 1);
    }
    const auto before = item_at(index);
    items_.insert(items_.begin() + index, std::move(added));
    place_child(content, after, before);
    content_added(*content);
    if (previous_current == -1 && items_.size() == 1)
    {
        repair_current_index(0);
    }
    else if (index <= previous_current)
    {
        repair_current_index(previous_current + 1);
    }
    else
    {
        repair_current_index(previous_current);
    }
    publish_state();
    content_changed();
}

void container::move_item(int from, int to)
{
    const int size = static_cast<int>(items_.size());
    if (from < 0 || from >= size)
    {
        return;
    }
    to = std::clamp(to, 0, size - 1);
    if (from == to)
    {
        return;
    }
    const auto current = item_at(*current_index);
    auto moved = std::move(items_[static_cast<std::size_t>(from)]);
    items_.erase(items_.begin() + from);
    items_.insert(items_.begin() + to, std::move(moved));
    std::vector<item_ptr> order;
    for (const auto& value : items_)
    {
        order.push_back(value.content);
    }
    order_children(order);
    repair_current_index(index_of(current.get()));
    publish_state();
    content_changed();
}

void container::remove_item(const item_ptr& content)
{
    const int position = index_of(content.get());
    if (position >= 0)
    {
        erase_entry(static_cast<std::size_t>(position));
    }
}

ptr<item> container::take_item(int index)
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
    {
        return {};
    }
    return erase_entry(static_cast<std::size_t>(index));
}

ptr<item> container::erase_entry(std::size_t position)
{
    const int removed_index = static_cast<int>(position);
    const int previous_current = *current_index;
    auto removed = std::move(items_[position]);
    items_.erase(items_.begin() + removed_index);
    removed.destroyed.disconnect();
    auto owned =
        removed.owned ? take_retained_item(removed.content) : ptr<item>{};
    if (removed.content && removed.content->parent() == this)
    {
        detach_child(removed.content);
    }
    if (removed_index < previous_current ||
        (removed_index == previous_current && removed_index > 0))
    {
        repair_current_index(previous_current - 1);
    }
    else
    {
        repair_current_index(previous_current);
    }
    publish_state();
    content_changed();
    return owned;
}

item_ptr container::item_at(int index) const
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
    {
        return {};
    }
    return items_[static_cast<std::size_t>(index)].content;
}

int container::index_of(const item* content) const
{
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        if (items_[i].content.get() == content)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void container::increment_current_index()
{
    if (*current_index + 1 < static_cast<int>(items_.size()))
    {
        current_index.set_current_value(*current_index + 1);
    }
}

void container::decrement_current_index()
{
    if (*current_index > 0)
    {
        current_index.set_current_value(*current_index - 1);
    }
}

void container::repair_current_index(int preferred)
{
    if (repairing_)
    {
        return;
    }
    const int repaired =
        items_.empty() || preferred == -1
            ? -1
            : std::clamp(preferred, 0, static_cast<int>(items_.size()) - 1);
    if (repaired != *current_index)
    {
        repairing_ = true;
        current_index.set_current_value(repaired);
        repairing_ = false;
    }
}

void container::publish_state()
{
    set_count(static_cast<int>(items_.size()));
    set_current_item(item_at(*current_index));
}

} // namespace circle
