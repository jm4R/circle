#pragma once

#include <circle/export.hpp>

#include <circle/flickable.hpp>
#include <circle/list_model.hpp>
#include <circle/reactive/property.hpp>
#include <circle/transition.hpp>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace circle {

class number_animation;

class CIRCLE_API list_view_base : public flickable
{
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
    readonly_property<int, list_view_base> count{0};
    property<tracking_ptr<transition>> add_transition;
    property<tracking_ptr<transition>> displaced;

    // Like QML, assigning a model selects its first row, and insertions and
    // removals keep the same row current. An assigned -1, or an index without
    // a row, stays as it is and has no current item.
    property<int> current_index{-1};
    // The current row's delegate while it is instantiated (visible); the view
    // recycles delegates, so an off-screen current row has none.
    readonly_property<item_ptr, list_view_base> current_item;
    readonly_property<item_ptr, list_view_base> highlight_item;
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
    void set_count(int value) { count.set(value); }
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_vertical() const { return *orientation == vertical; }

    virtual item_ptr instance_at(int index) const = 0;
    // Keeps the same row current across insertions and removals.
    void shift_current_index(int first, int count, bool inserted);
    // Republishes the current item and moves the highlight.
    void refresh_current();
    // A new model starts at its first row, except that the first model keeps
    // an index assigned before it.
    void select_first_row();
    // Keeps the index within a model that changed in an unknown way.
    void clamp_current_index();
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
    void move_current_index(int index);
    bool has_current_row() const;
    rect cell_rectangle(int index) const;

    ptr<number_animation> highlight_motion_;
    bool repairing_current_{};
    bool current_index_assigned_{};
    bool had_model_{};
};

template <typename T>
class list_view : public list_view_base
{
public:
    void set_model(tracking_ptr<list_model<T>> model)
    {
        model_connections_.clear();
        model_ = std::move(model);
        model_replaced_ = true;
        if (!model_)
        {
            request_reset();
            return;
        }
        model_connections_.emplace_back(
            model_.before_destroyed().connect([this] { set_model(nullptr); }));
        model_connections_.emplace_back(
            model_->rows_inserted.connect([this](int first, int count) {
                update_model([&] { on_rows_changed(first, count, true); });
            }));
        model_connections_.emplace_back(
            model_->rows_removed.connect([this](int first, int count) {
                update_model([&] { on_rows_changed(first, count, false); });
            }));
        model_connections_.emplace_back(
            model_->data_changed.connect([this](int first, int last) {
                update_model([&] { on_data_changed(first, last); });
            }));
        model_connections_.emplace_back(
            model_->model_reset.connect([this] { request_reset(); }));
        request_reset();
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
            update_visible();
        }
    }

protected:
    void update_visible() override
    {
        if (!updating_model_ && model_ && factory_)
        {
            update_model([this] { layout_delegates(); });
        }
    }

private:
    void layout_delegates()
    {
        if (!factory_ || !model_ || reset_pending_)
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
                if (reset_pending_)
                {
                    return;
                }
                auto e = take_or_create(i);
                if (!e)
                {
                    return;
                }
                if (reset_pending_)
                {
                    retire(std::move(e));
                    return;
                }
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

protected:
    item_ptr instance_at(int index) const override
    {
        const auto found = active_.find(index);
        if (found == active_.end())
        {
            return {};
        }
        return found->second->instance;
    }

    void reset_items() override
    {
        update_model([this] { retire_items(); });
    }

    void polish() override
    {
        list_view_base::polish();
        auto retired = std::exchange(retired_, {});
        for (const auto& child : retired)
        {
            take_retained_item(child).reset();
        }
        cleanup_children();
    }

private:
    // Delegate callbacks can still read their roles during destruction,
    // after the view's active and recycled entries have gone away.
    struct roles : attached_object
    {
        property<int> index{-1};
        property<T> data{};
    };

    struct entry
    {
        explicit entry(roles& row) : row{row} {}

        roles& row;
        item_ptr instance;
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
            e->row.index = index;
            if (!reset_pending_)
            {
                e->row.data = model_->at(index);
            }
            return e;
        }
        auto child = factory_();
        if (reset_pending_)
        {
            return {};
        }
        // Initialize the roles before setup so the initial values do not
        // animate.
        auto& row = child->template attached<roles>();
        row.index = index;
        row.data = model_->at(index);
        setup_(*child, row.index, row.data);
        auto e = std::make_unique<entry>(row);
        item::add(child);
        e->instance = retain_item(std::move(child));
        return e;
    }

    // Like QML, a reset leaves the old delegates alive until the next polish,
    // so a delegate's own handler that resets the model can still read its
    // index (-1 by then) and data.
    void retire_items()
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

    void request_reset()
    {
        update_model([this] { reset_pending_ = true; });
    }

    // A delegate callback can replace or destroy the model while we iterate
    // active_. Finish that operation before retiring the entries it uses.
    template <typename Fn>
    void update_model(Fn operation)
    {
        if (updating_model_)
        {
            reset_pending_ = true;
            nested_change_ = true;
            return;
        }
        struct update_guard
        {
            bool& updating;
            ~update_guard() { updating = false; }
        } guard{updating_model_};
        updating_model_ = true;
        operation();
        while (reset_pending_)
        {
            reset_pending_ = false;
            retire_items();
            set_count(model_ ? model_->size() : 0);
            if (std::exchange(model_replaced_, false))
            {
                select_first_row();
            }
            else if (nested_change_)
            {
                clamp_current_index();
            }
            nested_change_ = false;
            refresh_current();
            reset_position();
            layout_delegates();
        }
    }

    void retire(std::unique_ptr<entry> value)
    {
        value->instance->visible = false;
        reset_presentation(*value);
        value->row.index = -1;
        retired_.push_back(std::move(value->instance));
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
            value->row.index = destination;
            next[destination] = std::move(value);
        }
        active_ = std::move(next);
        if (reset_pending_)
        {
            return;
        }
        if (inserted)
        {
            for (int index = first; index < first + count; ++index)
            {
                added_indices_.insert(index);
            }
        }
        this->set_count(model_->size());
        shift_current_index(first, count, inserted);
        layout_delegates();
        added_indices_.clear();
    }

    void on_data_changed(int first, int last)
    {
        for (auto& [idx, e] : active_)
        {
            if (reset_pending_)
            {
                return;
            }
            if (idx >= first && idx <= last)
            {
                e->row.data = model_->at(idx);
            }
        }
    }

    tracking_ptr<list_model<T>> model_;
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;

    std::vector<std::unique_ptr<entry>> pool_;
    std::map<int, std::unique_ptr<entry>> active_;
    std::vector<item_ptr> retired_;
    std::vector<scoped_connection> model_connections_;
    std::set<int> added_indices_;
    bool updating_model_{};
    bool reset_pending_{};
    bool model_replaced_{};
    bool nested_change_{};
};

} // namespace circle
