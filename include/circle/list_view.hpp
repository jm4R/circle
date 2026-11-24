#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/flickable.hpp>
#include <circle/list_model.hpp>
#include <circle/transition.hpp>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace circle {

class number_animation;

class CIRCLE_API list_view_base : public flickable
{
protected:
    property<int> count_{0};
    property<item_ptr> current_item_;
    property<item_ptr> highlight_item_;

public:
    enum orientation_t
    {
        vertical,
        horizontal
    };

    // QML ListView.PositionMode. Visible is named ensure_visible (as Qt's
    // EnsureVisible scroll hint) so it does not hide item::visible.
    enum position_mode_t
    {
        beginning,
        center,
        end,
        ensure_visible,
        contain
    };

public: /*properties*/
    property<orientation_t> orientation{vertical};
    // Size of one cell along the scrolling axis: height when vertical, width
    // when horizontal. The other axis is stretched to the viewport.
    property<unit> cell_size{40};
    const read_only_property<int> count{count_};
    property<tracking_ptr<transition>> add_transition;
    property<tracking_ptr<transition>> displaced;

    // Like QML, a non-empty model starts at index 0; insertions and removals
    // keep the same row current where possible.
    property<int> current_index{-1};
    // The current row's delegate while it is instantiated (visible); the view
    // recycles delegates, so an off-screen current row has none.
    const read_only_property<item_ptr> current_item{current_item_};
    const read_only_property<item_ptr> highlight_item{highlight_item_};
    property<bool> highlight_follows_current_item{true};
    // Milliseconds; -1 derives the duration from highlight_move_velocity.
    property<int> highlight_move_duration{-1};
    property<unit> highlight_move_velocity{400};
    property<bool> key_navigation_enabled{true};
    property<bool> key_navigation_wraps{false};

public:
    ~list_view_base() override;

    void increment_current_index();
    void decrement_current_index();
    void position_view_at_index(int index, position_mode_t mode);
    void position_view_at_beginning();
    void position_view_at_end();
    // Row at a point in content coordinates, or -1.
    int index_at(unit x, unit y) const;

    // Creates the highlight drawn under the delegates at the current row;
    // the view owns it.
    template <typename T>
    tracking_ptr<T> set_highlight()
    {
        static_assert(std::is_base_of_v<item, T>, "Highlight must be an item");
        auto created = make_ptr<T>();
        auto result =
            static_pointer_cast<T>(item::tracking_from(created.get()));
        install_highlight(std::move(created));
        return result;
    }
    void clear_highlight();

protected:
    list_view_base();
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_vertical() const { return *orientation == vertical; }

    virtual item_ptr instance_at(int index) const = 0;
    // Keeps the same row current across insertions and removals.
    void shift_current_index(int first, int count, bool inserted);
    // Repairs the index for the current count, then republishes the current
    // item and moves the highlight.
    void refresh_current();
    // Like QML after a model reset, returns to the beginning of the content
    // and then brings the current row into view.
    void reset_position();

    virtual void update_visible() = 0;

    // Destroys all delegate instances so they are built from scratch. The
    // view writes only one axis per orientation, so recycled items would
    // keep stale coordinates on the axis it no longer controls.
    virtual void reset_items() = 0;

private:
    void install_highlight(ptr<item> highlight);
    void place_highlight(bool animate);
    rect cell_rectangle(int index) const;

    ptr<item> highlight_owner_;
    ptr<number_animation> highlight_motion_;
    bool repairing_current_{};
};

template <typename T>
class list_view : public list_view_base
{
public:
    void set_model(list_model<T>& model)
    {
        model_connections_.clear();
        reset_items();
        model_ = &model;
        model_connections_.emplace_back(
            model.rows_inserted.connect([this](int first, int count) {
                on_rows_changed(first, count, true);
            }));
        model_connections_.emplace_back(
            model.rows_removed.connect([this](int first, int count) {
                on_rows_changed(first, count, false);
            }));
        model_connections_.emplace_back(model.data_changed.connect(
            [this](int first, int last) { on_data_changed(first, last); }));
        model_connections_.emplace_back(model.model_reset.connect([this] {
            reset_items();
            on_model_changed();
            reset_position();
        }));
        on_model_changed();
        reset_position();
    }

    template <typename ItemType>
    void set_delegate(
        std::function<void(ItemType&, property<int>&, property<T>&)> fn)
    {
        reset_items();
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
        if (!factory_ || !setup_ || !model_ || updating_model_)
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
                reset_presentation(*it->second);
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
                auto e = take_or_create(i);
                e->index = i;
                e->data = model_->at(i);
                e->instance->visible = true;
                e->added = added_indices_.count(i) != 0;
                active_[i] = std::move(e);
            }
        }

        // Place cells along the scrolling axis and stretch them across the
        // other one; the delegate keeps control of its own size there.
        for (auto& [idx, e] : active_)
        {
            const rect previous{*e->instance->x, *e->instance->y,
                                *e->instance->width, *e->instance->height};
            const unit destination = idx * cs;
            if (e->transition_finished)
            {
                e->playback.reset();
                e->transition_finished = false;
            }
            const unit cross_size = vert ? *width : *height;
            if (!e->added && !e->displaced && e->playback &&
                e->destination == destination && e->cross_size == cross_size)
            {
                continue;
            }
            if (vert)
            {
                e->instance->y = destination;
                e->instance->width = *width;
            }
            else
            {
                e->instance->x = destination;
                e->instance->height = *height;
            }
            auto animation = e->added       ? *add_transition
                             : e->displaced ? *displaced
                             : e->playback  ? e->active_transition
                                            : tracking_ptr<transition>{};
            if (animation)
            {
                if (e->playback)
                {
                    e->playback->stop();
                }
                auto* value = e.get();
                e->destination = destination;
                e->cross_size = cross_size;
                e->active_transition = animation;
                e->playback = animation->run(
                    *e->instance,
                    [value] { value->transition_finished = true; }, previous);
            }
            e->added = e->displaced = false;
            if (e->transition_finished)
            {
                e->playback.reset();
                e->transition_finished = false;
            }
        }
        refresh_current();
    }

    item_ptr instance_at(int index) const override
    {
        const auto found = active_.find(index);
        if (found == active_.end())
        {
            return {};
        }
        return item::tracking_from(found->second->instance.get());
    }

    // Like QML, a reset leaves the old delegates alive until the next polish,
    // so a delegate's own handler that resets the model can still read its
    // index (-1 by then) and data.
    void reset_items() override
    {
        for (auto& [index, value] : active_)
        {
            retire(std::move(value));
        }
        for (auto& value : pool_)
        {
            retire(std::move(value));
        }
        active_.clear();
        pool_.clear();
        if (!retired_.empty())
        {
            set_polish_needed();
        }
    }

    void polish() override
    {
        list_view_base::polish();
        retired_.clear();
        cleanup_children();
    }

private:
    struct entry
    {
        property<int> index{-1};
        property<T> data{};
        ptr<item> instance;
        bool initialized{false};
        bool added{}, displaced{}, transition_finished{};
        unit destination{}, cross_size{};
        tracking_ptr<transition> active_transition;
        std::shared_ptr<transition_playback> playback;
    };

    std::unique_ptr<entry> take_or_create(int index)
    {
        if (!pool_.empty())
        {
            auto e = std::move(pool_.back());
            pool_.pop_back();
            return e;
        }
        // Create new entry: delegate called once, bindings set up
        auto e = std::make_unique<entry>();
        // Like a QML delegate, a new instance starts from its row's data,
        // so its initial state does not animate once it joins the scene.
        e->index = index;
        e->data = model_->at(index);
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
        count_ = model_->size();
        refresh_current();
        update_visible();
    }

    void retire(std::unique_ptr<entry> value)
    {
        value->instance->visible = false;
        reset_presentation(*value);
        value->index = -1;
        retired_.push_back(std::move(value));
    }

    void reset_presentation(entry& value)
    {
        if (value.playback)
        {
            value.playback->stop();
        }
        value.playback.reset();
        value.added = value.displaced = value.transition_finished = false;
    }

    void on_rows_changed(int first, int count, bool inserted)
    {
        updating_model_ = true;
        std::map<int, std::unique_ptr<entry>> next;
        for (auto& [index, value] : active_)
        {
            if (!inserted && index >= first && index < first + count)
            {
                value->instance->visible = false;
                reset_presentation(*value);
                pool_.push_back(std::move(value));
                continue;
            }
            const int destination =
                index >= first ? index + (inserted ? count : -count) : index;
            value->displaced = destination != index;
            value->index = destination;
            next[destination] = std::move(value);
        }
        active_ = std::move(next);
        if (inserted)
        {
            for (int index = first; index < first + count; ++index)
            {
                added_indices_.insert(index);
            }
        }
        this->count_ = model_->size();
        shift_current_index(first, count, inserted);
        updating_model_ = false;
        update_visible();
        added_indices_.clear();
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
    std::vector<std::unique_ptr<entry>> retired_;
    std::vector<scoped_connection> model_connections_;
    std::set<int> added_indices_;
    bool updating_model_{};
};

} // namespace circle
