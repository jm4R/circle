#pragma once

#include <circle/export.hpp>

#include <circle/flickable.hpp>
#include <circle/reactive/property.hpp>
#include <circle/table_model.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace circle {

namespace detail {
class row_extents;
} // namespace detail

enum class accessible_role;

struct table_cell
{
    int row{-1};
    int column{-1};

    bool is_valid() const { return row >= 0 && column >= 0; }
    friend bool operator==(table_cell, table_cell) = default;
    friend auto operator<=>(table_cell, table_cell) = default;
};

// The state of a cell for its delegate: it.attached<table_cell_state>().
class CIRCLE_API table_cell_state : public attached_object
{
public:
    readonly_property<bool, table_cell_state> selected{false};
    readonly_property<bool, table_cell_state> current{false};
    // An editor covers the cell.
    readonly_property<bool, table_cell_state> editing{false};

private:
    friend class table_view_base;
    void update(item& delegate, bool is_selected, bool is_current,
                bool is_edited);
};

class CIRCLE_API table_view_base : public flickable
{
public:
    enum position_mode_t
    {
        beginning,
        center,
        end,
        contain
    };

    enum sync_direction_t : unsigned
    {
        sync_horizontally = 1u << 0,
        sync_vertically = 1u << 1,
        sync_both = sync_horizontally | sync_vertically
    };

    enum selection_behavior_t
    {
        selection_disabled,
        select_cells,
        select_rows,
        select_columns
    };

    enum selection_mode_t
    {
        // One cell, or one row or column.
        single_selection,
        // One rectangle.
        contiguous_selection,
        extended_selection
    };

    // What opens the editor of a cell, once there is one.
    enum edit_trigger_t : unsigned
    {
        no_edit_triggers = 0,
        double_tapped = 1u << 0,
        // A click on the cell that is current already.
        selected_tapped = 1u << 1,
        // Return, Enter or F2.
        edit_key_pressed = 1u << 2,
        // Typing, which replaces the content.
        any_key_pressed = 1u << 3
    };

    enum selection_command_t
    {
        clear_and_select,
        add_to_selection,
        deselect,
        toggle
    };

    // Size of a row or column by its index; a negative one leaves the size to
    // the delegates and 0 hides the row or column.
    using size_provider = std::function<unit(int)>;

public: /*properties*/
    readonly_property<int, table_view_base> rows{0};
    readonly_property<int, table_view_base> columns{0};
    property<unit> row_spacing{0};
    property<unit> column_spacing{0};
    // Range of the cells in view, or -1.
    readonly_property<int, table_view_base> top_row{-1};
    readonly_property<int, table_view_base> bottom_row{-1};
    readonly_property<int, table_view_base> left_column{-1};
    readonly_property<int, table_view_base> right_column{-1};

    // Follows its row and column when others are inserted or removed.
    property<int> current_row{-1};
    property<int> current_column{-1};
    property<bool> key_navigation_enabled{true};
    // A click makes its cell current.
    property<bool> pointer_navigation_enabled{true};
    // What the user and select() can select. Shift with a key that moves the
    // current cell extends the selection; moving without it clears it.
    property<selection_behavior_t> selection_behavior{select_cells};
    property<selection_mode_t> selection_mode{extended_selection};
    // A click selects its cell, with Shift up to there and with Ctrl in
    // addition, and dragging with the mouse selects instead of scrolling.
    property<bool> select_by_mouse{false};
    // Combination of edit_trigger_t.
    property<unsigned> edit_triggers{double_tapped | edit_key_pressed};
    // The cell with an open editor, or an invalid one.
    readonly_property<table_cell, table_view_base> editing_cell;
    // Lets the user drag the borders of columns and rows.
    property<bool> resizable_columns{false};
    property<bool> resizable_rows{false};

    // Takes the sizes and the position of another view in the given
    // directions, such as a header those of its table.
    property<tracking_ptr<table_view_base>> sync_view;
    property<sync_direction_t> sync_direction{sync_both};

public: /*signals*/
    // A click that was not a drag.
    signal<table_cell> cell_clicked;
    signal<> selection_changed;

public:
    ~table_view_base() override;

    // A size set here wins over the provider; a negative one removes it.
    void set_column_width(int column, unit width);
    void set_row_height(int row, unit height);
    void clear_column_widths();
    void clear_row_heights();
    // The size set there, or -1.
    unit explicit_column_width(int column) const;
    unit explicit_row_height(int row) const;
    void set_column_width_provider(size_provider provider);
    void set_row_height_provider(size_provider provider);
    // The current size, or -1 before the column or row was shown.
    unit column_width(int column) const;
    unit row_height(int row) const;
    // Measures the delegates and asks the providers again. A size taken from
    // the delegates stays otherwise, also when their content changes.
    void force_layout();

    void position_view_at_cell(table_cell cell, position_mode_t mode);
    void position_view_at_row(int row, position_mode_t mode);
    void position_view_at_column(int column, position_mode_t mode);
    // Cell at a point in content coordinates; invalid over the spacing.
    table_cell cell_at_position(unit x, unit y) const;
    bool has_selection() const { return !selection_.empty(); }
    bool is_selected(table_cell cell) const;
    // Applies the command to the rectangle between two cells.
    void select(table_cell first, table_cell last,
                selection_command_t command = clear_and_select);
    void select_all();
    void clear_selection();
    // In the order of rows and columns. Prefer is_selected() for large tables.
    std::vector<table_cell> selected_cells() const;
    // Rows with at least one selected cell.
    std::vector<int> selected_rows() const;

    // Opens the editor set with set_editor() over a cell, which becomes
    // current. Returns false when the cell cannot be edited.
    bool edit(table_cell cell);
    // Hands the content of the editor to the commit function and closes it.
    // Return, Tab and losing the focus do the same; Tab goes on with the next
    // cell.
    void commit_editor();
    // Closes the editor without a commit, like Escape.
    void close_editor();
    item_ptr editor_item() const { return editor_; }
    // Limits editing to the cells for which the function returns true.
    void set_editable(std::function<bool(table_cell)> editable);

    // The delegate of a cell in view.
    item_ptr item_at_cell(table_cell cell) const { return instance_at(cell); }

protected:
    table_view_base();

    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    void describe_accessibility(
        accessible_description& description) const override;
    // Rows with their cells, for the cells in view.
    void collect_accessible_children(
        std::vector<accessible_node>& nodes) const override;
    bool perform_child_accessibility_action(item& child,
                                            accessible_action action) override;
    virtual accessible_role cell_role() const;

    // Place of a row in a tree.
    struct row_outline
    {
        int depth{};
        bool expandable{};
        bool expanded{};
    };
    virtual bool is_tree() const { return false; }
    virtual row_outline outline_of(int /*row*/) const { return {}; }
    virtual void toggle_row(int /*row*/) {}

    struct cell_range
    {
        int first_row{};
        int last_row{}; // exclusive
        int first_column{};
        int last_column{}; // exclusive

        bool contains(table_cell cell) const
        {
            return cell.row >= first_row && cell.row < last_row &&
                   cell.column >= first_column && cell.column < last_column;
        }
    };
    virtual item_ptr instance_at(table_cell cell) const = 0;
    // Handles a key that moves the current cell; returns whether it did.
    virtual bool navigate(key_code key);
    // Called for a click at a point of a cell. Returning true keeps it from
    // the current cell and from cell_clicked.
    virtual bool handle_click(table_cell /*cell*/, point /*inside*/,
                              bool /*double_click*/)
    {
        return false;
    }
    void move_current(int row, int column);
    void polish() override;
    void install_editor(std::function<ptr<item>(table_cell)> create,
                        std::function<void(table_cell, item&)> commit);
    bool is_editable(table_cell cell) const;
    // Whether a double click opens the editor of the cell.
    bool edits_on_double_click(table_cell cell) const;
    virtual rect editor_rectangle(table_cell cell) const
    {
        return cell_rectangle(cell);
    }
    void place_editor();

    // Calls apply_state() for every delegate.
    virtual void update_cell_states() = 0;
    void apply_state(item& delegate, table_cell cell) const;
    // Creates, recycles and places the delegates.
    virtual void update_cells() = 0;

    cell_range visible_cells() const;
    rect cell_rectangle(table_cell cell) const;
    // Whether the delegates have to give the size.
    bool needs_column_width(int column);
    bool needs_row_height(int row);
    void measure_column(int column, unit width);
    // Whether the width comes from the delegates and may still grow.
    bool widens_column(int column) const;
    // Lets inserted rows widen the columns, for a tree that expands.
    void widen_with_rows() { widens_with_rows_ = true; }
    bool takes_widening() { return std::exchange(widening_, false); }
    void measure_row(int row, unit height);
    unit column_offset(int column) const;
    unit row_offset(int row) const;
    // Keeps a cell in place after sizes before it changed; returns whether
    // that moved the content.
    bool settle(table_cell anchor, point offset);
    void publish_range(const cell_range& range);
    static void polish_delegate(item& delegate);

    void reset_table(int row_count, int column_count);
    void insert_rows(int first, int count);
    void remove_rows(int first, int count);
    void move_rows(int from, int to, int count);
    void insert_columns(int first, int count);
    void remove_columns(int first, int count);

private:
    struct axis
    {
        std::unique_ptr<detail::row_extents> extents;
        std::map<int, unit> explicit_sizes;
        size_provider provider;
    };
    // The axis of this view, or that of the view it follows.
    const axis& column_axis() const;
    const axis& row_axis() const;
    table_view_base* column_owner();
    table_view_base* row_owner();
    std::optional<unit> requested_size(const axis& from, int index) const;
    void set_size(axis& target, int index, unit size, unit spacing);
    bool needs_size(axis& target, int index, unit spacing);
    void forget_sizes(axis& target);
    void insert_into(axis& target, int first, int count);
    void remove_from(axis& target, int first, int count);
    void position_axis(bool vertical, int index, position_mode_t mode);
    void sizes_changed();
    void update_content_size();
    void follow_sync_view();
    void show_current();
    bool handle_editor_key(key_event& ev);
    bool handle_edit_key(key_event& ev);
    void edit_next(table_cell from, int step);
    void remove_editor();
    void change_selection(std::vector<cell_range> next);
    static void cut(std::vector<cell_range>& from, const cell_range& hole);
    cell_range selection_between(table_cell first, table_cell last) const;
    void click_selection(table_cell cell, key_modifiers modifiers);
    void take_click(table_cell cell, key_modifiers modifiers,
                    circle::focus_reason reason);
    void drag_selection(point content, bool adds);
    void refresh();

    // The column or row whose border is at this place, or -1.
    int border_at(const axis& from, unit position) const;
    void update_resize_cursor(point content);

    axis rows_;
    axis columns_;
    property<unit> total_width_{0};
    property<unit> total_height_{0};
    signal<> sizes_changed_;
    std::vector<scoped_connection> sync_connections_;
    bool moving_current_{};
    bool widens_with_rows_{};
    bool widening_{};

    std::function<ptr<item>(table_cell)> make_editor_;
    std::function<void(table_cell, item&)> commit_;
    std::function<bool(table_cell)> editable_;
    item_ptr editor_;
    scoped_connection editor_focus_;
    std::vector<item_ptr> closed_editors_;

    // Disjoint rectangles.
    std::vector<cell_range> selection_;
    // Where extending started.
    table_cell anchor_;
    std::vector<cell_range> selection_before_drag_;
    bool selects_by_drag_{};
    bool selecting_{};

    point press_;
    bool pressed_{};
    bool double_click_{};
    int resized_column_{-1};
    int resized_row_{-1};
    unit resize_start_{};
};

// Shows a table_model with a delegate for every cell in view. A column is as
// wide as the implicit widths of the cells shown first, a row as high as their
// implicit heights, unless the sizes are set.
template <typename T>
class table_view : public table_view_base
{
public:
    void set_model(tracking_ptr<table_model<T>> model)
    {
        connections_.clear();
        model_ = std::move(model);
        if (model_)
        {
            connections_.push_back(model_.before_destroyed().connect(
                [this] { set_model(nullptr); }));
            connections_.push_back(
                model_->rows_inserted.connect([this](int first, int count) {
                    change([=, this] {
                        remap([=](table_cell& cell) {
                            cell.row += cell.row >= first ? count : 0;
                            return true;
                        });
                        insert_rows(first, count);
                    });
                }));
            connections_.push_back(
                model_->rows_removed.connect([this](int first, int count) {
                    change([=, this] {
                        remap([=](table_cell& cell) {
                            const bool kept =
                                cell.row < first || cell.row >= first + count;
                            cell.row -= cell.row >= first + count ? count : 0;
                            return kept;
                        });
                        remove_rows(first, count);
                    });
                }));
            connections_.push_back(
                model_->rows_moved.connect([this](int from, int to, int count) {
                    change([=, this] {
                        remap([=](table_cell& cell) {
                            cell.row = detail::moved_row_index(cell.row, from,
                                                               to, count);
                            return true;
                        });
                        move_rows(from, to, count);
                    });
                }));
            connections_.push_back(
                model_->columns_inserted.connect([this](int first, int count) {
                    change([=, this] {
                        remap([=](table_cell& cell) {
                            cell.column += cell.column >= first ? count : 0;
                            return true;
                        });
                        insert_columns(first, count);
                    });
                }));
            connections_.push_back(
                model_->columns_removed.connect([this](int first, int count) {
                    change([=, this] {
                        remap([=](table_cell& cell) {
                            const bool kept = cell.column < first ||
                                              cell.column >= first + count;
                            cell.column -=
                                cell.column >= first + count ? count : 0;
                            return kept;
                        });
                        remove_columns(first, count);
                    });
                }));
            connections_.push_back(model_->data_changed.connect(
                [this](int top, int left, int bottom, int right) {
                    change([=, this] {
                        for (auto& [cell, value] : active_)
                        {
                            if (!reset_pending_ && cell.row >= top &&
                                cell.row <= bottom && cell.column >= left &&
                                cell.column <= right)
                            {
                                value->roles.data =
                                    model_->at(cell.row, cell.column);
                            }
                        }
                    });
                }));
            connections_.push_back(
                model_->model_reset.connect([this] { request_reset(); }));
        }
        request_reset();
    }

    template <typename ItemType>
    void set_delegate(
        std::function<void(ItemType&, property<int>& row, property<int>& column,
                           property<T>& data)>
            setup)
    {
        make_delegate_ = [setup](std::unique_ptr<entry>& created) {
            auto child = make_ptr<ItemType>();
            auto& roles = child->template attached<cell_roles>();
            created = std::make_unique<entry>(roles);
            return std::pair{
                ptr<item>{std::move(child)},
                std::function<void(item&)>{[setup, &roles](item& it) {
                    setup(static_cast<ItemType&>(it), roles.row, roles.column,
                          roles.data);
                }}};
        };
        request_reset();
    }

    // Lets the user edit cells in place. `load` gets a new editor and the value
    // of its cell; `commit` stores the content of the editor in your model.
    template <typename Editor>
    void set_editor(std::function<void(Editor&, const T&)> load,
                    std::function<void(table_cell, Editor&)> commit)
    {
        install_editor(
            [this, load](table_cell cell) {
                auto editor = make_ptr<Editor>();
                load(*editor, model_->at(cell.row, cell.column));
                return ptr<item>{std::move(editor)};
            },
            [commit](table_cell cell, item& editor) {
                commit(cell, static_cast<Editor&>(editor));
            });
    }

protected:
    item_ptr instance_at(table_cell cell) const override
    {
        const auto found = active_.find(cell);
        return found == active_.end() ? item_ptr{} : found->second->instance;
    }

    void update_cell_states() override
    {
        // A handler can change the model and with it the shown cells.
        std::vector<std::pair<item_ptr, table_cell>> shown;
        shown.reserve(active_.size());
        for (const auto& [cell, value] : active_)
        {
            shown.emplace_back(value->instance, cell);
        }
        for (const auto& [instance, cell] : shown)
        {
            if (instance && instance_at(cell) == instance)
            {
                apply_state(*instance, cell);
            }
        }
    }

    void update_cells() override
    {
        if (!changing_)
        {
            change([] {});
        }
    }

    void polish() override
    {
        table_view_base::polish();
        for (const auto& child : std::exchange(retired_, {}))
        {
            take_retained_item(child).reset();
        }
        cleanup_children();
    }

private:
    // Delegates can read their roles until they are destroyed.
    struct cell_roles : attached_object
    {
        property<int> row{-1};
        property<int> column{-1};
        property<T> data{};
    };

    struct entry
    {
        explicit entry(cell_roles& values) : roles{values} {}

        cell_roles& roles;
        item_ptr instance;
    };

    // Runs a change of the model and lays the cells out. A callback of a
    // delegate can change the model meanwhile, which starts from scratch
    // afterwards.
    template <typename Operation>
    void change(Operation operation)
    {
        if (changing_)
        {
            reset_pending_ = true;
            return;
        }
        struct change_guard
        {
            bool& changing;
            ~change_guard() { changing = false; }
        } guard{changing_};
        changing_ = true;
        operation();
        if (!reset_pending_)
        {
            layout();
        }
        while (reset_pending_)
        {
            reset_pending_ = false;
            retire_cells();
            reset_table(model_ ? model_->rows() : 0,
                        model_ ? model_->columns() : 0);
            layout();
        }
    }

    void request_reset()
    {
        if (changing_)
        {
            reset_pending_ = true;
            return;
        }
        change([this] { reset_pending_ = true; });
    }

    // Changes the places of the shown cells and recycles those for which
    // `place` returns false.
    template <typename Place>
    void remap(Place place)
    {
        std::map<table_cell, std::unique_ptr<entry>> next;
        for (auto& [cell, value] : active_)
        {
            auto moved = cell;
            if (!place(moved))
            {
                recycle(std::move(value));
                continue;
            }
            value->roles.row = moved.row;
            value->roles.column = moved.column;
            next[moved] = std::move(value);
        }
        active_ = std::move(next);
    }

    void recycle(std::unique_ptr<entry> value)
    {
        value->instance->visible = false;
        pool_.push_back(std::move(value));
    }

    void retire(std::unique_ptr<entry> value)
    {
        value->instance->visible = false;
        value->roles.row = -1;
        value->roles.column = -1;
        retired_.push_back(std::move(value->instance));
    }

    // As in item_view, old delegates live until the next polish, because one
    // of them may have caused the reset.
    void retire_cells()
    {
        for (auto& [cell, value] : active_)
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

    // Returns null when a callback changed the model.
    entry* show(table_cell cell)
    {
        if (const auto found = active_.find(cell); found != active_.end())
        {
            return found->second.get();
        }
        std::unique_ptr<entry> value;
        std::function<void(item&)> setup;
        ptr<item> child;
        if (!pool_.empty())
        {
            value = std::move(pool_.back());
            pool_.pop_back();
        }
        else
        {
            std::tie(child, setup) = make_delegate_(value);
        }
        value->roles.row = cell.row;
        value->roles.column = cell.column;
        if (!reset_pending_)
        {
            value->roles.data = model_->at(cell.row, cell.column);
        }
        if (child)
        {
            // The roles have their values before the setup binds to them.
            setup(*child);
            this->insert_child(child);
            value->instance = retain_item(std::move(child));
        }
        value->instance->visible = true;
        auto* result = value.get();
        active_[cell] = std::move(value);
        return reset_pending_ ? nullptr : result;
    }

    void layout()
    {
        if (!model_ || !make_delegate_)
        {
            publish_range({});
            return;
        }
        // Measured sizes can differ from the estimates and bring other cells
        // into view.
        constexpr int maximum_passes = 10;
        for (int pass = 0; pass < maximum_passes; ++pass)
        {
            const auto range = visible_cells();
            const auto anchor = first_kept_cell(range);
            const point offset{column_offset(anchor.column),
                               row_offset(anchor.row)};
            for (auto it = active_.begin(); it != active_.end();)
            {
                if (range.contains(it->first))
                {
                    ++it;
                    continue;
                }
                recycle(std::move(it->second));
                it = active_.erase(it);
            }
            for (int row = range.first_row; row < range.last_row; ++row)
            {
                for (int column = range.first_column;
                     column < range.last_column; ++column)
                {
                    if (!show({row, column}))
                    {
                        return;
                    }
                }
            }
            if (!measure(range))
            {
                return;
            }
            const bool moved = settle(anchor, offset);
            const auto settled = visible_cells();
            if (!moved && settled.first_row == range.first_row &&
                settled.last_row == range.last_row &&
                settled.first_column == range.first_column &&
                settled.last_column == range.last_column)
            {
                break;
            }
        }
        cell_range shown = visible_cells();
        for (auto& [cell, value] : active_)
        {
            const auto place = cell_rectangle(cell);
            auto& instance = *value->instance;
            instance.x = place.x;
            instance.y = place.y;
            instance.width = place.width;
            instance.height = place.height;
        }
        publish_range(active_.empty() ? cell_range{} : shown);
        place_editor();
        update_cell_states();
    }

    // The cell whose row and column were shown before and stay in view.
    table_cell first_kept_cell(const cell_range& range) const
    {
        table_cell kept{range.first_row, range.first_column};
        std::optional<table_cell> found;
        for (const auto& [cell, value] : active_)
        {
            if (range.contains(cell))
            {
                found = found ? table_cell{std::min(found->row, cell.row),
                                           std::min(found->column, cell.column)}
                              : cell;
            }
        }
        return found.value_or(kept);
    }

    // Takes missing sizes from the delegates; the heights last, as wrapped
    // text depends on the width.
    bool measure(const cell_range& range)
    {
        const bool widening = takes_widening();
        for (int column = range.first_column; column < range.last_column;
             ++column)
        {
            // An estimate that was too small brought more columns than fit.
            if (column > range.first_column &&
                column_offset(column) >= *content_x + *width)
            {
                break;
            }
            const bool widens = widening && widens_column(column);
            if (!widens && !needs_column_width(column))
            {
                continue;
            }
            unit width = widens ? column_width(column) : unit{0};
            for (int row = range.first_row; row < range.last_row; ++row)
            {
                auto& instance = *active_.at({row, column})->instance;
                polish_delegate(instance);
                width = std::max(width, *instance.implicit_width);
            }
            measure_column(column, width);
        }
        for (int row = range.first_row; row < range.last_row; ++row)
        {
            if (row > range.first_row &&
                row_offset(row) >= *content_y + *height)
            {
                break;
            }
            if (!needs_row_height(row))
            {
                continue;
            }
            unit height{};
            for (int column = range.first_column; column < range.last_column;
                 ++column)
            {
                auto& instance = *active_.at({row, column})->instance;
                instance.width = cell_rectangle({row, column}).width;
                polish_delegate(instance);
                height = std::max(height, *instance.implicit_height);
            }
            measure_row(row, height);
        }
        return !reset_pending_;
    }

    tracking_ptr<table_model<T>> model_;
    std::vector<scoped_connection> connections_;
    std::function<std::pair<ptr<item>, std::function<void(item&)>>(
        std::unique_ptr<entry>&)>
        make_delegate_;
    std::map<table_cell, std::unique_ptr<entry>> active_;
    std::vector<std::unique_ptr<entry>> pool_;
    std::vector<item_ptr> retired_;
    bool changing_{};
    bool reset_pending_{};
};

} // namespace circle
