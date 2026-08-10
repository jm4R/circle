#pragma once

#include <circle/item.hpp>
#include <circle/list_model.hpp>

#include <cassert>
#include <functional>
#include <memory>
#include <vector>

namespace circle {

template <typename T>
class repeater : public item
{
public:
    property<int> count{0};

    repeater() { visible = false; }

    void set_target(item_ptr target) { target_ = std::move(target); }

    void set_model(list_model<T>& model)
    {
        model_ = &model;
        model.rows_inserted.connect(
            [this](int first, int cnt) { on_inserted(first, cnt); });
        model.rows_removed.connect(
            [this](int first, int cnt) { on_removed(first, cnt); });
        model.data_changed.connect(
            [this](int first, int last) { on_data_changed(first, last); });
        model.model_reset.connect([this] { rebuild(); });
        rebuild();
    }

    template <typename ItemType>
    void set_delegate(
        std::function<void(ItemType&, property<int>&, property<T>&)> fn)
    {
        factory_ = [] { return make_ptr<ItemType>(); };
        setup_ = [fn](item& it, property<int>& idx, property<T>& data) {
            fn(static_cast<ItemType&>(it), idx, data);
        };
        if (model_)
        {
            rebuild();
        }
    }

    item* item_at(int index)
    {
        if (index >= 0 && index < static_cast<int>(entries_.size()))
        {
            return &*entries_[index]->instance;
        }
        return nullptr;
    }

private:
    struct entry
    {
        property<int> index{-1};
        property<T> data{};
        ptr<item> instance;
    };

    void rebuild()
    {
        entries_.clear();
        if (!model_ || !factory_ || !setup_)
        {
            return;
        }

        // The instances destroyed above still occupy slots in the target's
        // child list until it is flushed, which would shift our indices.
        if (target_)
        {
            target_->ensure_positioned();
        }

        const int n = model_->size();
        entries_.reserve(n);
        for (int i = 0; i < n; ++i)
        {
            auto e = std::make_unique<entry>();
            e->index = i;
            e->data = model_->at(i);
            e->instance = factory_();
            setup_(*e->instance, e->index, e->data);
            insert_into_target(e->instance, i);
            entries_.push_back(std::move(e));
        }
        count = n;
    }

    void on_inserted(int first, int cnt)
    {
        if (!factory_ || !setup_)
        {
            return;
        }

        if (target_)
        {
            target_->ensure_positioned();
        }

        for (int i = 0; i < cnt; ++i)
        {
            int idx = first + i;
            auto e = std::make_unique<entry>();
            e->index = idx;
            e->data = model_->at(idx);
            e->instance = factory_();
            setup_(*e->instance, e->index, e->data);
            insert_into_target(e->instance, idx);
            entries_.insert(entries_.begin() + idx, std::move(e));
        }
        // Update indices after insertion point
        for (int i = first + cnt; i < static_cast<int>(entries_.size()); ++i)
        {
            entries_[i]->index = i;
        }
        count = static_cast<int>(entries_.size());
    }

    void on_removed(int first, int cnt)
    {
        entries_.erase(entries_.begin() + first,
                       entries_.begin() + first + cnt);
        // Destroying the instances above leaves dead slots in the target and
        // breaks the positioning chain; flushing rebuilds it.
        if (target_)
        {
            target_->ensure_positioned();
        }
        // Update indices after removal point
        for (int i = first; i < static_cast<int>(entries_.size()); ++i)
        {
            entries_[i]->index = i;
        }
        count = static_cast<int>(entries_.size());
    }

    void on_data_changed(int first, int last)
    {
        for (int i = first; i <= last && i < static_cast<int>(entries_.size());
             ++i)
        {
            entries_[i]->data = model_->at(i);
        }
    }

    // Index in the target's child list where this repeater's block begins.
    // Items are inserted right after the repeater itself, so that model order
    // matches visual order even when the target has other children.
    std::size_t target_block_start()
    {
        auto& siblings = target_->children();
        for (std::size_t i = 0; i < siblings.size(); ++i)
        {
            if (siblings[i].get() == static_cast<item*>(this))
            {
                return i + 1;
            }
        }
        return siblings.size();
    }

    void insert_into_target(item_ptr child, int model_index)
    {
        // A repeater is not visible itself, so items parented to it would
        // never be rendered. Adding to the target (repeater's parent) is the
        // only correct behaviour - see set_target().
        assert(target_ && "repeater has no target; items would not render");
        if (!target_)
        {
            return;
        }
        target_->insert(std::move(child),
                        target_block_start() +
                            static_cast<std::size_t>(model_index));
    }

    item_ptr target_{};
    list_model<T>* model_{};
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;
    std::vector<std::unique_ptr<entry>> entries_;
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

template <typename ItemType, typename T>
repeat_builder<ItemType, T> make_repeat_builder(item& parent,
                                                list_model<T>& model)
{
    auto rep = parent.template add<repeater<T>>();
    rep->set_target(parent.tracking_from(&parent));
    rep->set_model(model);
    return {rep};
}

} // namespace detail

} // namespace circle
