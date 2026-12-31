#pragma once

#include <circle/item.hpp>
#include <circle/list_model.hpp>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace circle {

template <typename T>
class repeater : public item
{
public:
    static constexpr bool creates_siblings = true;
    readonly_property<int, repeater> count{0};

    repeater() { visible = false; }

    // The delegates become children of the target like declared ones: rows of a
    // menu, tabs of a tab_bar and so on.
    template <typename Pointer>
    void set_target(const Pointer& target)
    {
        using target_type = std::remove_cvref_t<decltype(*target)>;
        insert_ = {};
        if (!target)
        {
            return;
        }
        insert_ = [target = tracking_ptr<target_type>{target}](
                      const item_ptr& sibling, item_ptr child) mutable {
            if (!target)
            {
                return;
            }
            if constexpr (requires { typename target_type::child_container; })
            {
                static_cast<typename target_type::child_container&>(*target)
                    .insert_after(sibling, std::move(child));
            }
            else
            {
                static_cast<item&>(*target).insert_after(sibling,
                                                         std::move(child));
            }
        };
    }
    void set_target(std::nullptr_t) { insert_ = {}; }

    void set_model(tracking_ptr<list_model<T>> model)
    {
        model_connections_.clear();
        model_ = std::move(model);
        if (!model_)
        {
            request_reset();
            return;
        }
        model_connections_.emplace_back(
            model_.before_destroyed().connect([this] { set_model(nullptr); }));
        model_connections_.emplace_back(model_->rows_inserted.connect(
            [this](int first, int size) { on_inserted(first, size); }));
        model_connections_.emplace_back(
            model_->rows_removed.connect([this](int first, int size) {
                if (factory_)
                {
                    enqueue({change_kind::remove, first, size, {}});
                }
            }));
        model_connections_.emplace_back(
            model_->rows_moved.connect([this](int from, int to, int size) {
                if (factory_)
                {
                    change moved{change_kind::move, from, size, {}};
                    moved.destination = to;
                    enqueue(std::move(moved));
                }
            }));
        model_connections_.emplace_back(
            model_->data_changed.connect([this](int first, int last) {
                if (factory_)
                {
                    enqueue({change_kind::update, first, 0,
                             snapshot(first, last - first + 1)});
                }
            }));
        model_connections_.emplace_back(
            model_->model_reset.connect([this] { request_reset(); }));
        request_reset();
    }

    template <typename ItemType>
    void set_delegate(
        std::function<void(ItemType&, property<int>&, property<T>&)> fn)
    {
        factory_ = std::make_shared<delegate_factory>(
            [fn = std::move(fn)](property<int>& index, property<T>& data) {
                auto child = make_ptr<ItemType>();
                fn(*child, index, data);
                return ptr<item>{std::move(child)};
            });
        if (model_)
        {
            request_reset();
        }
    }

    item_ptr item_at(int index) const
    {
        if (index >= 0 && index < static_cast<int>(entries_.size()))
        {
            return entries_[index]->instance;
        }
        return nullptr;
    }

private:
    // Row state exists before its delegate, so setup can remove pending rows.
    struct entry
    {
        property<int> index{-1};
        property<T> data{};
        ptr<item> instance;
        // Inserts may create other rows while this row is still in setup.
        bool constructing{};
        bool create_now{};
        std::uint64_t data_sequence{};
    };
    enum class change_kind
    {
        reset,
        insert,
        remove,
        move,
        update
    };
    struct change
    {
        change_kind kind;
        int first;
        int size;
        std::vector<T> values;
        std::vector<std::shared_ptr<entry>> targets{};
        std::uint64_t sequence{};
        int destination{};
    };
    using delegate_factory =
        std::function<ptr<item>(property<int>&, property<T>&)>;

    std::vector<T> snapshot(int first, int size) const
    {
        std::vector<T> values;
        values.reserve(size);
        for (int i = 0; i < size; ++i)
        {
            values.push_back(model_->at(first + i));
        }
        return values;
    }

    void request_reset()
    {
        if (!factory_)
        {
            return;
        }
        auto values = model_ ? snapshot(0, model_->size()) : std::vector<T>{};
        ++revision_;
        pending_.clear();
        enqueue({change_kind::reset, 0, 0, std::move(values)});
    }

    void on_inserted(int first, int size)
    {
        if (factory_)
        {
            enqueue({change_kind::insert, first, 0, snapshot(first, size)});
        }
    }

    void enqueue(change value)
    {
        value.sequence = ++change_sequence_;
        // Earlier queued structural changes may not have installed these rows
        // yet.
        if (value.kind == change_kind::update && pending_.empty())
        {
            auto first = entries_.begin() + value.first;
            value.targets.assign(first, first + value.values.size());
        }
        pending_.push_back(std::move(value));
        process_changes();
    }

    auto find_entry(const std::shared_ptr<entry>& current)
    {
        const int index = *current->index;
        if (index >= 0 && static_cast<std::size_t>(index) < entries_.size() &&
            entries_[index] == current)
        {
            return entries_.begin() + index;
        }
        return std::find(entries_.begin(), entries_.end(), current);
    }

    void update_indices()
    {
        auto self = tracking_from(this);
        const auto revision = revision_;
        while (self && dirty_index_ < entries_.size())
        {
            const auto index = dirty_index_++;
            auto current = entries_[index];
            current->index = static_cast<int>(index);
            if (!self || revision != revision_)
            {
                return;
            }
        }
        if (self)
        {
            dirty_index_ = no_dirty_index;
        }
    }

    void apply(change value)
    {
        auto self = tracking_from(this);
        const auto revision = revision_;
        std::vector<std::shared_ptr<entry>> removed;
        if (value.kind != change_kind::update)
        {
            dirty_index_ =
                std::min(dirty_index_, static_cast<std::size_t>(value.first));
        }
        if (value.kind == change_kind::move)
        {
            move_entries(value);
        }
        if (value.kind == change_kind::reset)
        {
            removed = std::move(entries_);
        }
        else if (value.kind == change_kind::remove)
        {
            auto first = entries_.begin() + value.first;
            auto last = first + value.size;
            removed.assign(first, last);
            entries_.erase(first, last);
        }
        if (value.kind == change_kind::insert ||
            value.kind == change_kind::reset)
        {
            std::vector<std::shared_ptr<entry>> added;
            for (const auto& data : value.values)
            {
                auto next = std::make_shared<entry>();
                next->data = data;
                next->data_sequence = value.sequence;
                next->create_now = factory_depth_ > 0 || applying_depth_ > 1;
                added.push_back(std::move(next));
            }
            entries_.insert(entries_.begin() + value.first, added.begin(),
                            added.end());
        }
        else if (value.kind == change_kind::update)
        {
            if (value.targets.empty())
            {
                auto first = entries_.begin() + value.first;
                value.targets.assign(first, first + value.values.size());
            }
            for (std::size_t i = 0; i < value.values.size(); ++i)
            {
                auto current = value.targets[i];
                if (current->data_sequence > value.sequence ||
                    find_entry(current) == entries_.end())
                {
                    continue;
                }
                current->data_sequence = value.sequence;
                current->data = value.values[i];
                if (!self || revision != revision_)
                {
                    return;
                }
            }
        }
        if (value.kind == change_kind::move)
        {
            for (int index = value.destination;
                 index < value.destination + value.size; ++index)
            {
                if (const item_ptr moved = entries_[index]->instance)
                {
                    insert_into_target(moved, index);
                }
                if (!self || revision != revision_)
                {
                    return;
                }
            }
        }
        update_indices();
        if (!self || revision != revision_)
        {
            return;
        }
        count.set(static_cast<int>(entries_.size()));
    }

    void move_entries(const change& value)
    {
        const auto begin = entries_.begin();
        const int from = value.first;
        const int to = value.destination;
        dirty_index_ = std::min(dirty_index_, static_cast<std::size_t>(to));
        if (from < to)
        {
            std::rotate(begin + from, begin + from + value.size,
                        begin + to + value.size);
        }
        else
        {
            std::rotate(begin + to, begin + from, begin + from + value.size);
        }
    }

    void create_entry(std::shared_ptr<entry> current)
    {
        auto self = tracking_from(this);
        auto factory = factory_;
        const auto revision = revision_;
        current->constructing = true;
        current->create_now = false;
        ++factory_depth_;
        ptr<item> instance;
        try
        {
            instance = (*factory)(current->index, current->data);
        }
        catch (...)
        {
            current->constructing = false;
            if (self)
            {
                --factory_depth_;
            }
            throw;
        }
        current->constructing = false;
        if (!self)
        {
            return;
        }
        --factory_depth_;
        if (revision != revision_)
        {
            return;
        }
        auto position = find_entry(current);
        if (position == entries_.end())
        {
            return;
        }
        const auto index = static_cast<int>(position - entries_.begin());
        current->instance = std::move(instance);
        insert_into_target(current->instance, index);
    }

    void flush_changes()
    {
        auto self = tracking_from(this);
        ++applying_depth_;
        try
        {
            while (self && !pending_.empty())
            {
                auto next = std::move(pending_.front());
                pending_.pop_front();
                apply(std::move(next));
            }
        }
        catch (...)
        {
            if (self)
            {
                --applying_depth_;
            }
            throw;
        }
        if (!self)
        {
            return;
        }
        --applying_depth_;
        while (self && factory_)
        {
            auto next = std::find_if(
                entries_.begin(), entries_.end(), [](const auto& value) {
                    return value->create_now && !value->instance &&
                           !value->constructing;
                });
            if (next == entries_.end())
            {
                break;
            }
            auto current = *next;
            create_entry(std::move(current));
            if (self && !pending_.empty())
            {
                flush_changes();
            }
        }
    }

    void process_changes()
    {
        if (processing_)
        {
            if (factory_depth_ > 0 || applying_depth_ > 0)
            {
                flush_changes();
            }
            return;
        }
        auto self = tracking_from(this);
        processing_ = true;
        try
        {
            while (self)
            {
                flush_changes();
                if (!self)
                {
                    return;
                }
                if (!factory_)
                {
                    break;
                }
                auto next = std::find_if(
                    entries_.begin(), entries_.end(), [](const auto& value) {
                        return !value->instance && !value->constructing;
                    });
                if (next == entries_.end())
                {
                    break;
                }
                auto current = *next;
                create_entry(std::move(current));
            }
        }
        catch (...)
        {
            if (self)
            {
                processing_ = false;
            }
            throw;
        }
        if (self)
        {
            processing_ = false;
        }
    }

    void insert_into_target(item_ptr child, int model_index)
    {
        assert(insert_ && "repeater has no target; items would not render");
        if (!insert_)
        {
            return;
        }
        item_ptr after = tracking_from(this);
        for (int i = model_index - 1; i >= 0; --i)
        {
            if (entries_[i]->instance)
            {
                after = entries_[i]->instance;
                break;
            }
        }
        insert_(after, std::move(child));
    }

    std::function<void(const item_ptr&, item_ptr)> insert_;
    tracking_ptr<list_model<T>> model_;
    std::shared_ptr<delegate_factory> factory_;
    // Rows must outlive tracking invalidation even if a derived constructor
    // throws. Keep each delegate with its roles through nested model changes.
    struct rows : attached_object
    {
        std::vector<std::shared_ptr<entry>> entries;
    };
    std::vector<std::shared_ptr<entry>>& entries_ = attached<rows>().entries;
    std::deque<change> pending_;
    std::size_t revision_{};
    std::size_t factory_depth_{};
    bool processing_{};
    std::size_t applying_depth_{};
    std::uint64_t change_sequence_{};
    static constexpr std::size_t no_dirty_index =
        std::numeric_limits<std::size_t>::max();
    std::size_t dirty_index_{no_dirty_index};
    std::vector<scoped_connection> model_connections_;
};

namespace detail {

template <typename ItemType, typename T>
struct repeat_builder
{
    tracking_ptr<repeater<T>> rep;

    template <typename Fn>
    void operator+(Fn&& fn)
    {
        rep->template set_delegate<ItemType>(std::forward<Fn>(fn));
    }
};

// The host is the item that has the parent's children.
template <typename ItemType, typename Parent, typename Model>
auto make_repeat_builder(Parent& parent, item& host, const Model& model)
{
    using T = typename Model::value_type::value_type;
    auto rep = host.template add<repeater<T>>();
    rep->set_target(parent.tracking_from(&parent));
    rep->set_model(model);
    return repeat_builder<ItemType, T>{rep};
}

} // namespace detail

} // namespace circle
