#pragma once

#include <circle/item.hpp>
#include <circle/list_model.hpp>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace circle {

class list_view_base : public item
{
public:
    property<unit> row_height{40};
    property<unit> content_y{0};
    property<int> count{0};

    bool is_mouse_target() const override;

protected:
    list_view_base();

    void render(gfx::context& ctx) override;
    void on_event(const event& ev) override;

    void clamp_scroll();
    virtual void update_visible() = 0;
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
            on_model_changed();
    }

protected:
    void update_visible() override
    {
        if (!factory_ || !setup_ || !model_)
            return;

        const int total = *count;
        const unit rh = *row_height;
        const unit h = *height;
        const unit cy = *content_y;

        int first = 0;
        int last = 0;

        if (total > 0 && rh > unit{0})
        {
            first = static_cast<int>(
                static_cast<float>(cy) / static_cast<float>(rh));
            last = static_cast<int>(
                (static_cast<float>(cy + h) / static_cast<float>(rh)) + 1);
            if (first < 0)
                first = 0;
            if (last > total)
                last = total;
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

        // Update y positions
        for (auto& [idx, e] : active_)
        {
            e->instance->y = idx * rh - cy;
            e->instance->width = *width;
        }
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
            return;
        count = model_->size();
        clamp_scroll();
        update_visible();
    }

    void on_data_changed(int first, int last)
    {
        for (auto& [idx, e] : active_)
        {
            if (idx >= first && idx <= last)
                e->data = model_->at(idx);
        }
    }

    list_model<T>* model_{};
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;

    std::vector<std::unique_ptr<entry>> pool_;
    std::map<int, std::unique_ptr<entry>> active_;
};

} // namespace circle
