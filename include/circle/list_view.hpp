#pragma once

#include <circle/flickable.hpp>
#include <circle/list_model.hpp>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace circle {

class list_view_base : public flickable
{
public:
    enum orientation_t
    {
        vertical,
        horizontal
    };

public: /*properties*/
    property<orientation_t> orientation{vertical};
    // Size of one cell along the scrolling axis: height when vertical, width
    // when horizontal. The other axis is stretched to the viewport.
    property<unit> cell_size{40};
    property<int> count{0};

protected:
    list_view_base();

    bool is_vertical() const { return *orientation == vertical; }

    virtual void update_visible() = 0;

    // Destroys all delegate instances so they are built from scratch. The
    // view writes only one axis per orientation, so recycled items would
    // keep stale coordinates on the axis it no longer controls.
    virtual void reset_items() = 0;
};

template <typename T>
class list_view : public list_view_base
{
public:
    void set_model(list_model<T>& model)
    {
        model_ = &model;
        model.rows_inserted.connect([this](int, int) { on_model_changed(); });
        model.rows_removed.connect([this](int, int) { on_model_changed(); });
        model.data_changed.connect(
            [this](int first, int last) { on_data_changed(first, last); });
        model.model_reset.connect([this] { on_model_changed(); });
        on_model_changed();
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
            on_model_changed();
        }
    }

protected:
    void update_visible() override
    {
        if (!factory_ || !setup_ || !model_)
        {
            return;
        }

        const bool vert = is_vertical();
        const int total = *count;
        const unit cs = *cell_size;
        const unit viewport = vert ? *height : *width;
        const unit scroll = vert ? *content_y : *content_x;

        int first = 0;
        int last = 0;

        if (total > 0 && cs > unit{0})
        {
            first = static_cast<int>(static_cast<float>(scroll) /
                                     static_cast<float>(cs));
            last = static_cast<int>((static_cast<float>(scroll + viewport) /
                                     static_cast<float>(cs)) +
                                    1);
            if (first < 0)
            {
                first = 0;
            }
            if (last > total)
            {
                last = total;
            }
        }

        // Return active entries outside visible range to pool
        for (auto it = active_.begin(); it != active_.end();)
        {
            if (it->first < first || it->first >= last)
            {
                it->second->instance->visible = false;
                pool_.push_back(std::move(it->second));
                it = active_.erase(it);
            }
            else
            {
                ++it;
            }
        }

        // Activate entries for visible indices
        for (int i = first; i < last; ++i)
        {
            if (active_.count(i) == 0)
            {
                auto e = take_or_create();
                e->index = i;
                e->data = model_->at(i);
                e->instance->visible = true;
                active_[i] = std::move(e);
            }
        }

        // Place cells along the scrolling axis and stretch them across the
        // other one; the delegate keeps control of its own size there.
        for (auto& [idx, e] : active_)
        {
            if (vert)
            {
                e->instance->y = idx * cs;
                e->instance->width = *width;
            }
            else
            {
                e->instance->x = idx * cs;
                e->instance->height = *height;
            }
        }
    }

    void reset_items() override
    {
        active_.clear();
        pool_.clear();
    }

private:
    struct entry
    {
        property<int> index{-1};
        property<T> data{};
        ptr<item> instance;
        bool initialized{false};
    };

    std::unique_ptr<entry> take_or_create()
    {
        if (!pool_.empty())
        {
            auto e = std::move(pool_.back());
            pool_.pop_back();
            return e;
        }
        // Create new entry: delegate called once, bindings set up
        auto e = std::make_unique<entry>();
        e->instance = factory_();
        setup_(*e->instance, e->index, e->data);
        e->initialized = true;
        item::add(e->instance);
        return e;
    }

    void on_model_changed()
    {
        if (!model_)
        {
            return;
        }
        count = model_->size();
        update_visible();
    }

    void on_data_changed(int first, int last)
    {
        for (auto& [idx, e] : active_)
        {
            if (idx >= first && idx <= last)
            {
                e->data = model_->at(idx);
            }
        }
    }

    list_model<T>* model_{};
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;

    std::vector<std::unique_ptr<entry>> pool_;
    std::map<int, std::unique_ptr<entry>> active_;
};

} // namespace circle
