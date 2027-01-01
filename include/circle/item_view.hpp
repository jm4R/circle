#pragma once

#include <circle/export.hpp>

#include <circle/flickable.hpp>
#include <circle/list_model.hpp>
#include <circle/reactive/property.hpp>
#include <circle/transition.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace circle {

class number_animation;

namespace detail {
class row_extents;
} // namespace detail

// What list_view and grid_view have in common, like ItemView in QML.
class CIRCLE_API item_view_base : public flickable
{
public:
    // QML ItemView.PositionMode. Visible is named ensure_visible (as Qt's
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
    readonly_property<int, item_view_base> count{0};
    property<tracking_ptr<transition>> add_transition;
    // For rows moved by the model; the others that make room use displaced.
    property<tracking_ptr<transition>> move_transition;
    property<tracking_ptr<transition>> displaced;

    // Like QML, assigning a model selects its first row, and insertions and
    // removals keep the same row current. An assigned -1, or an index without
    // a row, stays as it is and has no current item.
    property<int> current_index{-1};
    // The current row's delegate while it is instantiated (visible); the view
    // recycles delegates, so an off-screen current row has none.
    readonly_property<item_ptr, item_view_base> current_item;
    readonly_property<item_ptr, item_view_base> highlight_item;
    readonly_property<item_ptr, item_view_base> header_item;
    readonly_property<item_ptr, item_view_base> footer_item;
    property<bool> highlight_follows_current_item{true};
    // Milliseconds; -1 derives the duration from highlight_move_velocity.
    property<int> highlight_move_duration{-1};
    property<unit> highlight_move_velocity{400};
    property<bool> key_navigation_enabled{true};
    property<bool> key_navigation_wraps{false};

public:
    ~item_view_base() override;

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

    // Creates an item before the first or after the last row, which scrolls
    // with them. The view owns it and stretches it like a row.
    template <typename T>
    tracking_ptr<T> set_header()
    {
        auto created = make_ptr<T>();
        auto result = tracking_ptr<T>{created};
        install_edge(header_, header_item, std::move(created));
        return result;
    }
    template <typename T>
    tracking_ptr<T> set_footer()
    {
        auto created = make_ptr<T>();
        auto result = tracking_ptr<T>{created};
        install_edge(footer_, footer_item, std::move(created));
        return result;
    }
    void clear_header() { install_edge(header_, header_item, {}); }
    void clear_footer() { install_edge(footer_, footer_item, {}); }

protected:
    item_view_base();
    void describe_accessibility(
        accessible_description& description) const override;
    // The rows in view, among the other children by their place.
    void collect_accessible_children(
        std::vector<accessible_node>& nodes) const override;
    // A press makes the row current.
    bool perform_child_accessibility_action(item& child,
                                            accessible_action action) override;

    // The direction of scrolling. Changing it rebuilds the delegates.
    bool is_vertical() const { return *scrolls_vertically_; }
    void set_vertical(bool value);
    // Handles an arrow key; returns whether it is one of the view.
    virtual bool navigate(key_code key) = 0;
    // Selects a row, or wraps to `wrapped` when it does not exist.
    void step_to(int index, int wrapped);

    // Rows side by side in one line across the scrolling axis.
    int lanes() const { return lanes_; }
    // Lines of several rows, or of one row that fills the view across.
    void set_lanes(int value, unit lane_size);
    // Called before the delegates follow a change of the viewport.
    virtual void update_lanes() {}
    // Size of the delegate across the axis, or its place in a line.
    unit across(int index) const;
    void place_across(item& delegate, int index) const;
    void set_fixed_row_size(unit size);
    void set_row_spacing(unit value);
    virtual unit fixed_row_size() const { return 0; }
    // Follows changed properties.
    void refresh();

    virtual item_ptr instance_at(int index) const = 0;
    virtual bool has_sections() const { return false; }
    // Size of the section label that belongs to a visible row.
    virtual unit label_size_at(int /*index*/) const { return 0; }
    // How much of a row at the start of the view the current label covers.
    virtual unit covered_at_start(int /*index*/) const { return 0; }
    virtual bool keeps_label_at_start() const { return false; }
    virtual void publish_section(std::string /*value*/) {}
    // Keeps the same row current across insertions and removals.
    void shift_current_index(int first, int count, bool inserted);
    void follow_current_row(int from, int to, int moved);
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

    // Row bookkeeping for the delegates.
    bool measures_rows() const;
    unit row_offset(int index) const;
    // First row reaching into the viewport.
    int first_visible_row() const;
    bool starts_in_view(int index) const;
    // Measures the header and footer.
    void update_edges();
    // Lays the delegate out now, so its size is known.
    static void polish_delegate(item& delegate);
    void measure_row(int index, unit size);
    void reset_rows(int size);
    // Like QML, rows inserted or removed before the first visible one leave
    // the visible rows where they are. Return the change of content position.
    unit insert_rows(int first, int added);
    unit remove_rows(int first, int removed);
    unit move_rows(int from, int to, int moved);
    // Keeps `anchor`, which started at `offset` before rows were measured, in
    // place. Returns the change of content position.
    unit settle_rows(int anchor, unit offset);
    // Brings the current row into view once more after rows were measured.
    bool correct_position();

    // Destroys all delegate instances so they are built from scratch. The
    // view writes only one axis per orientation, so recycled items would
    // keep stale coordinates on the axis it no longer controls.
    virtual void reset_items() = 0;

private:
    // The header or footer.
    struct edge_item
    {
        unit extent{};
        std::vector<scoped_connection> connections;
    };
    void install_edge(edge_item& edge,
                      readonly_property<item_ptr, item_view_base>& shown,
                      ptr<item> created);

    void install_highlight(ptr<item> highlight);
    void place_highlight(bool animate);
    void move_current_index(int index);
    bool has_current_row() const;
    rect cell_rectangle(int index) const;
    // Replaces the modes that depend on the current position with the edge
    // the row has to reach, or with nothing when it is in view.
    std::optional<position_mode_t> target_edge(int index,
                                               position_mode_t mode) const;
    unit position_for(int index, position_mode_t edge) const;
    void update_content_extent();
    unit move_content(unit delta);

    int line_count() const;
    void move_highlight(ptr<number_animation>& motion, property<unit>& moving,
                        unit destination, bool animate);

    // Sizes of the lines, which are the rows of a list.
    std::unique_ptr<detail::row_extents> rows_;
    int lanes_{1};
    unit lane_size_{};
    property<bool> scrolls_vertically_{true};
    property<unit> content_extent_{0};
    edge_item header_;
    edge_item footer_;
    std::optional<position_mode_t> reset_edge_;

    ptr<number_animation> highlight_motion_;
    ptr<number_animation> highlight_across_motion_;
    bool repairing_current_{};
    bool current_index_assigned_{};
    bool had_model_{};
};

namespace detail {

// Delegates of a view for the rows of a model.
template <typename T, typename Base>
class item_view : public Base
{
protected:
    using Base::across;
    using Base::clamp_current_index;
    using Base::cleanup_children;
    using Base::correct_position;
    using Base::first_visible_row;
    using Base::fixed_row_size;
    using Base::follow_current_row;
    using Base::insert_rows;
    using Base::is_vertical;
    using Base::keeps_label_at_start;
    using Base::lanes;
    using Base::measure_row;
    using Base::measures_rows;
    using Base::move_rows;
    using Base::place_across;
    using Base::polish_delegate;
    using Base::publish_section;
    using Base::refresh_current;
    using Base::remove_rows;
    using Base::reset_position;
    using Base::reset_rows;
    using Base::retain_item;
    using Base::row_offset;
    using Base::select_first_row;
    using Base::set_polish_needed;
    using Base::settle_rows;
    using Base::shift_current_index;
    using Base::starts_in_view;
    using Base::take_retained_item;
    using Base::update_edges;

public:
    using Base::add_transition;
    using Base::content_x;
    using Base::content_y;
    using Base::count;
    using Base::current_index;
    using Base::displaced;
    using Base::height;
    using Base::move_transition;
    using Base::width;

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
            model_->rows_moved.connect([this](int from, int to, int count) {
                update_model([&] { on_rows_moved(from, to, count); });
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
    template <typename LabelType, typename Criterion>
    void install_section(
        Criterion criterion,
        std::function<void(LabelType&, property<std::string>&)> setup)
    {
        remove_section();
        section_of_ = [criterion](const T& value) -> std::string {
            return std::invoke(criterion, value);
        };
        make_label_ = [setup] {
            auto created = make_ptr<LabelType>();
            auto& text = created->template attached<label_role>().section;
            setup(*created, text);
            return ptr<item>{std::move(created)};
        };
    }
    void remove_section()
    {
        reset_items();
        section_of_ = {};
        make_label_ = {};
        retire_label(pinned_label_);
        publish_section({});
    }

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
        laying_out_ = true;
        struct layout_guard
        {
            bool& laying_out;
            ~layout_guard() { laying_out = false; }
        } guard{laying_out_};

        // Measuring a row before the visible ones moves the content, which
        // can bring other rows into view.
        constexpr int maximum_passes = 10;
        for (int pass = 0; pass < maximum_passes; ++pass)
        {
            const int first = first_visible_row();
            const int anchor = first_kept_row(first);
            const unit anchor_offset = row_offset(anchor);
            recycle_rows([&](int index) {
                return index < first || !starts_in_view(index);
            });
            int last = first;
            for (; last >= 0 && last < *count &&
                   (last == first || starts_in_view(last));
                 ++last)
            {
                if (!activate(last))
                {
                    return;
                }
            }
            recycle_rows([&](int index) { return index >= last; });
            if (!shift_rows(settle_rows(anchor, anchor_offset)))
            {
                break;
            }
        }

        // Place cells along the scrolling axis and stretch them across the
        // other one; the delegate keeps control of its own size there.
        for (auto& [idx, e] : active_)
        {
            const rect previous{*e->instance->x, *e->instance->y,
                                *e->instance->width, *e->instance->height};
            const unit label_size = place_label(idx, *e);
            const unit destination = row_offset(idx) + label_size;
            if (e->transition_finished)
            {
                e->playback.reset();
                e->transition_finished = false;
            }
            const unit cross_size = across(idx);
            if (!e->added && !e->moved && !e->displaced && e->playback &&
                e->destination == destination && e->cross_size == cross_size)
            {
                continue;
            }
            (vert ? e->instance->y : e->instance->x) = destination;
            place_across(*e->instance, idx);
            auto animation = e->added       ? *add_transition
                             : e->moved     ? *move_transition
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
            e->added = e->moved = e->displaced = false;
            if (e->transition_finished)
            {
                e->playback.reset();
                e->transition_finished = false;
            }
        }
        place_current_label();
        refresh_current();
        for (const auto& [index, value] : active_)
        {
            if (measures_rows() && value->measured != extent_of(*value))
            {
                sizes_changed_ = true;
                set_polish_needed();
            }
        }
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

    bool has_sections() const override { return bool(section_of_); }

    unit label_size_at(int index) const override
    {
        const auto found = active_.find(index);
        return found == active_.end() ? unit{0} : found->second->label_size;
    }

    unit covered_at_start(int index) const override
    {
        return keeps_label_at_start() && pinned_label_ && has_sections() &&
                       model_ && index < model_->size() &&
                       !starts_section(index)
                   ? along(*pinned_label_)
                   : unit{0};
    }

    void reset_items() override
    {
        update_model([this] { retire_items(); });
    }

    void polish() override
    {
        Base::polish();
        auto retired = std::exchange(retired_, {});
        for (const auto& child : retired)
        {
            take_retained_item(child).reset();
        }
        cleanup_children();
        update_edges();
        if (std::exchange(sizes_changed_, false))
        {
            update_visible();
        }
    }

private:
    // The first row that was already shown and stays in view, or `first`. A
    // row inserted at the start of the view takes the place of the others.
    int first_kept_row(int first) const
    {
        const auto kept = active_.lower_bound(first);
        return kept != active_.end() && added_indices_.count(first) == 0 &&
                       starts_in_view(kept->first)
                   ? kept->first
                   : first;
    }

    template <typename Predicate>
    void recycle_rows(Predicate is_outside)
    {
        for (auto it = active_.begin(); it != active_.end();)
        {
            if (is_outside(it->first))
            {
                it->second->instance->visible = false;
                release_label(it->second->label);
                reset_presentation(*it->second);
                pool_.push_back(std::move(it->second));
                it = active_.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    // Returns false when a callback of the delegate replaced the model.
    bool activate(int index)
    {
        if (reset_pending_)
        {
            return false;
        }
        auto found = active_.find(index);
        if (found == active_.end())
        {
            auto created = take_or_create(index);
            if (!created)
            {
                return false;
            }
            if (reset_pending_)
            {
                retire(std::move(created));
                return false;
            }
            created->instance->visible = true;
            created->added = added_indices_.count(index) != 0;
            found = active_.emplace(index, std::move(created)).first;
        }
        if (measures_rows())
        {
            auto& value = *found->second;
            place_across(*value.instance, index);
            polish_delegate(*value.instance);
            update_label(index, value);
            value.measured = extent_of(value);
            measure_row(index, value.measured);
        }
        return !reset_pending_;
    }

    // The rows keep their place in the viewport while the content moves.
    bool shift_rows(unit delta)
    {
        if (delta == 0)
        {
            return false;
        }
        for (auto& [index, value] : active_)
        {
            auto& position =
                is_vertical() ? value->instance->y : value->instance->x;
            position = *position + delta;
        }
        return true;
    }

    // Delegate callbacks can still read their roles during destruction,
    // after the view's active and recycled entries have gone away.
    struct roles : attached_object
    {
        property<int> index{-1};
        property<T> data{};
    };

    struct label_role : attached_object
    {
        property<std::string> section;
    };

    struct entry
    {
        explicit entry(roles& row) : row{row} {}

        roles& row;
        item_ptr instance;
        bool added{}, moved{}, displaced{}, transition_finished{};
        unit destination{}, cross_size{}, measured{};
        scoped_connection size_changed;
        item_ptr label;
        unit label_size{};
        tracking_ptr<transition> active_transition;
        std::shared_ptr<transition_playback> playback;
    };

    unit along(const item& value) const
    {
        return is_vertical() ? *value.height : *value.width;
    }

    std::string section_at(int index) const
    {
        return section_of_(model_->at(index));
    }

    bool starts_section(int index) const
    {
        return index == 0 || section_at(index) != section_at(index - 1);
    }

    item_ptr take_label()
    {
        if (!label_pool_.empty())
        {
            auto result = std::move(label_pool_.back());
            label_pool_.pop_back();
            result->visible = true;
            return result;
        }
        auto created = make_label_();
        this->insert_child(created);
        auto result = retain_item(std::move(created));
        for (auto* size : {&result->width, &result->height})
        {
            size->value_changed().connect([this] {
                if (!laying_out_)
                {
                    sizes_changed_ = true;
                    set_polish_needed();
                }
            });
        }
        return result;
    }

    void release_label(item_ptr& label)
    {
        if (label)
        {
            label->visible = false;
            label_pool_.push_back(std::exchange(label, {}));
        }
    }

    void retire_label(item_ptr& label)
    {
        if (label)
        {
            label->visible = false;
            retired_.push_back(std::exchange(label, {}));
            set_polish_needed();
        }
    }

    void show_section(const item_ptr& label, std::string section)
    {
        label->template attached<label_role>().section = std::move(section);
        (is_vertical() ? label->width : label->height) =
            is_vertical() ? *width : *height;
        polish_delegate(*label);
    }

    void update_label(int index, entry& value)
    {
        if (!has_sections() || !starts_section(index))
        {
            release_label(value.label);
            return;
        }
        if (!value.label)
        {
            value.label = take_label();
        }
        show_section(value.label, section_at(index));
    }

    unit place_label(int index, entry& value)
    {
        value.label_size = value.label ? along(*value.label) : unit{0};
        if (value.label)
        {
            (is_vertical() ? value.label->y : value.label->x) =
                row_offset(index);
        }
        return value.label_size;
    }

    // The next label pushes the current one out of the view.
    void place_current_label()
    {
        const int first = has_sections() ? first_visible_row() : -1;
        if (first < 0)
        {
            release_label(pinned_label_);
            publish_section({});
            return;
        }
        const auto section = section_at(first);
        const unit start = is_vertical() ? *content_y : *content_x;
        if (!keeps_label_at_start() || start <= row_offset(0))
        {
            release_label(pinned_label_);
        }
        else
        {
            if (!pinned_label_)
            {
                pinned_label_ = take_label();
            }
            show_section(pinned_label_, section);
            pinned_label_->z = 1;
            unit place = start;
            for (const auto& [index, value] : active_)
            {
                const unit offset = row_offset(index);
                if (value->label && index > first)
                {
                    place = std::min(place, offset - along(*pinned_label_));
                }
            }
            (is_vertical() ? pinned_label_->y : pinned_label_->x) = place;
        }
        publish_section(section);
    }

    unit extent_of(const entry& value) const
    {
        const unit fixed = fixed_row_size();
        const unit row = fixed > 0 ? fixed : along(*value.instance);
        return row + (value.label ? along(*value.label) : unit{0});
    }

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
        this->insert_child(child);
        e->instance = retain_item(std::move(child));
        auto& extent = is_vertical() ? e->instance->height : e->instance->width;
        e->size_changed = extent.value_changed().connect([this] {
            if (!laying_out_ && measures_rows())
            {
                sizes_changed_ = true;
                set_polish_needed();
            }
        });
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
        for (auto& label : label_pool_)
        {
            retire_label(label);
        }
        label_pool_.clear();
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
            reset_rows(model_ ? model_->size() : 0);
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
            constexpr int maximum_corrections = 10;
            for (int pass = 0; pass < maximum_corrections && !reset_pending_ &&
                               correct_position();
                 ++pass)
            {
                layout_delegates();
            }
        }
    }

    void retire(std::unique_ptr<entry> value)
    {
        value->instance->visible = false;
        reset_presentation(*value);
        value->row.index = -1;
        retire_label(value->label);
        retired_.push_back(std::move(value->instance));
    }

    void reset_presentation(entry& value)
    {
        if (value.playback)
        {
            value.playback->stop();
        }
        value.playback.reset();
        value.added = value.moved = value.displaced = false;
        value.transition_finished = false;
    }

    void on_rows_changed(int first, int count, bool inserted)
    {
        std::map<int, std::unique_ptr<entry>> next;
        for (auto& [index, value] : active_)
        {
            if (!inserted && index >= first && index < first + count)
            {
                value->instance->visible = false;
                release_label(value->label);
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
        const unit shift =
            inserted ? insert_rows(first, count) : remove_rows(first, count);
        if (shift_rows(shift))
        {
            for (auto& [index, value] : active_)
            {
                value->displaced = false;
            }
        }
        shift_current_index(first, count, inserted);
        layout_delegates();
        added_indices_.clear();
    }

    void on_rows_moved(int from, int to, int count)
    {
        std::map<int, std::unique_ptr<entry>> next;
        for (auto& [index, value] : active_)
        {
            const int destination =
                detail::moved_row_index(index, from, to, count);
            value->moved = index >= from && index < from + count;
            value->row.index = destination;
            next[destination] = std::move(value);
        }
        active_ = std::move(next);
        if (reset_pending_)
        {
            return;
        }
        shift_rows(move_rows(from, to, count));
        for (auto& [index, value] : active_)
        {
            const auto& position =
                is_vertical() ? value->instance->y : value->instance->x;
            const auto& lane =
                is_vertical() ? value->instance->x : value->instance->y;
            const bool changes_place =
                *position != row_offset(index) + value->label_size ||
                (lanes() > 1 && *lane != across(index));
            value->displaced = changes_place && !value->moved;
            value->moved = changes_place && value->moved;
        }
        follow_current_row(from, to, count);
        layout_delegates();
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
        if (has_sections())
        {
            layout_delegates();
        }
    }

    tracking_ptr<list_model<T>> model_;
    std::function<ptr<item>()> factory_;
    std::function<void(item&, property<int>&, property<T>&)> setup_;

    std::vector<std::unique_ptr<entry>> pool_;
    std::map<int, std::unique_ptr<entry>> active_;
    std::vector<item_ptr> retired_;
    std::function<std::string(const T&)> section_of_;
    std::function<ptr<item>()> make_label_;
    std::vector<item_ptr> label_pool_;
    item_ptr pinned_label_;
    std::vector<scoped_connection> model_connections_;
    std::set<int> added_indices_;
    bool updating_model_{};
    bool laying_out_{};
    bool sizes_changed_{};
    bool reset_pending_{};
    bool model_replaced_{};
    bool nested_change_{};
};

} // namespace detail

} // namespace circle
