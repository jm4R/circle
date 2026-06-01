#pragma once

#include <circle/item.hpp>
#include <circle/list_model.hpp>

#include <functional>
#include <memory>
#include <vector>

namespace circle {

template <typename T>
class repeater : public item
{
public:
    property<int> count{0};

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
            rebuild();
    }

    item* item_at(int index)
    {
        if (index >= 0 && index < static_cast<int>(entries_.size()))
            return &*entries_[index]->instance;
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
            return;

        const int n = model_->size();
        entries_.reserve(n);
        for (int i = 0; i < n; ++i)
        {
            auto e = std::make_unique<entry>();
            e->index = i;
            e->data = model_->at(i);
            e->instance = factory_();
            setup_(*e->instance, e->index, e->data);
            item::add(e->instance);
            entries_.push_back(std::move(e));
        }
        count = n;
    }

    void on_inserted(int first, int cnt)
    {
        if (!factory_ || !setup_)
            return;

        for (int i = 0; i < cnt; ++i)
        {
            int idx = first + i;
            auto e = std::make_unique<entry>();
            e->index = idx;
            e->data = model_->at(idx);
            e->instance = factory_();
            setup_(*e->instance, e->index, e->data);
            item::add(e->instance);
            entries_.insert(entries_.begin() + idx, std::move(e));
        }
        // Update indices after insertion point
        for (int i = first + cnt;
             i < static_cast<int>(entries_.size()); ++i)
        {
            entries_[i]->index = i;
        }
        count = static_cast<int>(entries_.size());
    }

    void on_removed(int first, int cnt)
    {
        entries_.erase(entries_.begin() + first,
                       entries_.begin() + first + cnt);
        // Update indices after removal point
        for (int i = first; i < static_cast<int>(entries_.size()); ++i)
        {
            entries_[i]->index = i;
        }
        count = static_cast<int>(entries_.size());
    }

    void on_data_changed(int first, int last)
    {
        for (int i = first;
             i <= last && i < static_cast<int>(entries_.size()); ++i)
        {
            entries_[i]->data = model_->at(i);
        }
    }

    list_model<T>* model_{};
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;
    std::vector<std::unique_ptr<entry>> entries_;
};

} // namespace circle
