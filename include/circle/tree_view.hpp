#pragma once

#include <circle/export.hpp>

#include <circle/reactive/bind.hpp>
#include <circle/table_view.hpp>
#include <circle/tree_model.hpp>

#include <algorithm>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>

namespace circle {

// The default delegate of a tree_view with texts: an arrow for rows that have
// children, and the text.
class CIRCLE_API tree_view_delegate : public item
{
public: /*properties*/
    property<std::string> text;
    // Only the first column shows the tree.
    property<bool> is_tree_node{true};
    property<int> depth{0};
    property<bool> expanded{false};
    property<bool> has_children{false};
    // In the current row, or selected.
    property<bool> highlighted{false};
    property<unit> indentation{20};

public:
    tree_view_delegate();
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    void on_theme_changed() override;

private:
    unit text_start() const;
    void update_implicit_size();
};

// Shows a tree_model as a table whose first column can be expanded. The rows
// of the table are the visible nodes; delegates get them as tree_item<T>.
template <typename T>
class tree_view : public table_view<tree_item<T>>
{
    using table = table_view<tree_item<T>>;

public: /*properties*/
    // Width of a level and of the arrow, which a click expands or collapses.
    // 0 when the delegates handle that themselves.
    property<unit> indentation{20};

public:                    /*signals*/
    signal<int> expanded;  // (row)
    signal<int> collapsed; // (row)

public:
    tree_view()
    {
        this->widen_with_rows();
        if constexpr (std::is_convertible_v<T, std::string>)
        {
            table::template set_delegate<tree_view_delegate>(
                [this](tree_view_delegate& it, property<int>& row,
                       property<int>& column, property<tree_item<T>>& data) {
                    it.text = BIND((data, shown), std::string{shown.value});
                    it.depth = BIND((data, shown), shown.depth);
                    it.expanded = BIND((data, shown), shown.expanded);
                    it.has_children = BIND((data, shown), shown.has_children);
                    it.is_tree_node = BIND((column, index), index == 0);
                    it.highlighted = BIND(
                        (row, own), (this->current_row, chosen),
                        (it.attached<table_cell_state>().selected, selected),
                        selected || own == chosen);
                    it.indentation = BIND_EQ(this->indentation);
                });
        }
    }

    void set_model(tracking_ptr<tree_model<T>> model)
    {
        table::set_model(nullptr);
        lines_ = {};
        if (model)
        {
            lines_ = make_ptr<detail::flat_tree_model<T>>(std::move(model));
            table::set_model(lines_);
        }
    }

    bool is_expanded(int row) const
    {
        return has_row(row) && lines_->is_expanded(row);
    }
    // Number of nodes above the row, or -1.
    int depth(int row) const { return has_row(row) ? lines_->depth(row) : -1; }
    tree_node node_at(int row) const
    {
        return has_row(row) ? lines_->node_at(row) : root_node;
    }
    // Row of a node, or -1 below a collapsed one.
    int row_of(tree_node node) const
    {
        return lines_ ? lines_->row_of(node) : -1;
    }

    void expand(int row)
    {
        if (has_row(row) && lines_->has_children(row) &&
            !lines_->is_expanded(row))
        {
            lines_->expand(row, 1);
            expanded(row);
        }
    }
    // Rows below the collapsed one keep their state for the next time.
    void collapse(int row) { collapse(row, false); }
    void toggle_expanded(int row)
    {
        is_expanded(row) ? collapse(row) : expand(row);
    }
    // The row, or all of them without one, with everything below or with the
    // given number of levels.
    void expand_recursively(int row = -1, int levels = -1)
    {
        if (row < 0 && lines_)
        {
            const auto current = node_at(*this->current_row);
            lines_->expand_all(levels);
            restore_current(current);
            expanded(-1);
        }
        else if (has_row(row) && lines_->has_children(row) && levels != 0)
        {
            const auto current = node_at(*this->current_row);
            lines_->expand(row, levels);
            restore_current(current);
            expanded(row);
        }
    }
    void collapse_recursively(int row = -1)
    {
        if (row >= 0)
        {
            collapse(row, true);
        }
        else if (lines_)
        {
            auto current = node_at(*this->current_row);
            const auto above = lines_->ancestors(current);
            lines_->collapse_all();
            restore_current(above.empty() ? current : above.front());
            collapsed(-1);
        }
    }
    // Expands everything above a node, so that it is shown.
    void expand_to(tree_node node)
    {
        if (lines_)
        {
            for (const auto above : lines_->ancestors(node))
            {
                expand(row_of(above));
            }
        }
    }

protected:
    bool is_tree() const override { return true; }
    table_view_base::row_outline outline_of(int row) const override
    {
        return has_row(row)
                   ? table_view_base::row_outline{lines_->depth(row),
                                                  lines_->has_children(row),
                                                  lines_->is_expanded(row)}
                   : table_view_base::row_outline{};
    }
    void toggle_row(int row) override { toggle_expanded(row); }

    bool navigate(key_code key) override
    {
        const int row = *this->current_row;
        if (key == key_code::right && has_row(row))
        {
            const bool changes = lines_->has_children(row) && !is_expanded(row);
            expand(row);
            return changes;
        }
        if (key == key_code::left && has_row(row))
        {
            const bool changes = is_expanded(row);
            collapse(row);
            return changes;
        }
        return table::navigate(key);
    }

    bool handle_click(table_cell cell, point inside, bool double_click) override
    {
        if (!has_row(cell.row) || !lines_->has_children(cell.row))
        {
            return false;
        }
        constexpr unit margin = 4;
        const unit start = margin + *indentation * lines_->depth(cell.row);
        const bool on_arrow = cell.column == 0 && inside.x >= start &&
                              inside.x < start + *indentation;
        if (on_arrow || (double_click && !this->edits_on_double_click(cell)))
        {
            toggle_expanded(cell.row);
        }
        return on_arrow;
    }

    // Beside the arrow and the indentation.
    rect editor_rectangle(table_cell cell) const override
    {
        auto place = table::editor_rectangle(cell);
        if (cell.column == 0 && *indentation > 0 && has_row(cell.row))
        {
            const unit taken =
                std::min(place.width, *indentation * (depth(cell.row) + 1));
            place.x += taken;
            place.width -= taken;
        }
        return place;
    }

private:
    bool has_row(int row) const { return lines_ && lines_->contains(row); }

    void collapse(int row, bool recursively)
    {
        if (!has_row(row) || (!recursively && !lines_->is_expanded(row)))
        {
            return;
        }
        // The current row must not end up out of sight.
        const int current = *this->current_row;
        const bool hidden = current > row && current < lines_->end_of(row);
        const int column = *this->current_column;
        lines_->collapse(row, recursively);
        if (hidden)
        {
            this->move_current(row, column);
        }
        collapsed(row);
    }

    void restore_current(tree_node node)
    {
        if (node != root_node)
        {
            this->move_current(row_of(node), *this->current_column);
        }
    }

    ptr<detail::flat_tree_model<T>> lines_;
};

} // namespace circle
