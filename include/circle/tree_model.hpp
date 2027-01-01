#pragma once

#include <circle/reactive/ptr.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/table_model.hpp>

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace circle {

// Names a node of a tree_model as long as the node exists.
using tree_node = std::uint64_t;
// Not shown itself; its children are the top rows.
inline constexpr tree_node root_node = 0;

template <typename T>
class tree_model
{
public:
    using value_type = T;

    virtual ~tree_model() = default;

    virtual int columns() const = 0;
    virtual int child_count(tree_node parent) const = 0;
    virtual tree_node child(tree_node parent, int index) const = 0;
    virtual tree_node parent(tree_node node) const = 0;
    virtual T at(tree_node node, int column) const = 0;

    signal<tree_node, int, int> rows_inserted; // (parent, first, count)
    signal<tree_node, int, int> rows_removed;  // (parent, first, count)
    signal<tree_node, int, int> data_changed;  // (node, first, last column)
    signal<> model_reset;
};

// A tree that stores its cells.
template <typename T>
class vector_tree_model : public tree_model<T>
{
public:
    explicit vector_tree_model(int columns = 1) : columns_{columns}
    {
        nodes_[root_node] = {};
    }

    int columns() const override { return columns_; }
    int child_count(tree_node parent) const override
    {
        return static_cast<int>(nodes_.at(parent).children.size());
    }
    tree_node child(tree_node parent, int index) const override
    {
        return nodes_.at(parent).children[static_cast<std::size_t>(index)];
    }
    tree_node parent(tree_node node) const override
    {
        return nodes_.at(node).parent;
    }
    T at(tree_node node, int column) const override
    {
        return nodes_.at(node).cells[static_cast<std::size_t>(column)];
    }

    tree_node append(tree_node parent, std::vector<T> cells)
    {
        return insert(parent, child_count(parent), std::move(cells));
    }
    tree_node insert(tree_node parent, int index, std::vector<T> cells)
    {
        cells.resize(static_cast<std::size_t>(columns_));
        const auto node = ++last_node_;
        nodes_[node] = {parent, {}, std::move(cells)};
        auto& siblings = nodes_.at(parent).children;
        siblings.insert(siblings.begin() + index, node);
        this->rows_inserted(parent, index, 1);
        return node;
    }
    // Removes a node with everything below it.
    void remove(tree_node node)
    {
        const auto parent = nodes_.at(node).parent;
        auto& siblings = nodes_.at(parent).children;
        const auto place = std::ranges::find(siblings, node);
        const int index = static_cast<int>(place - siblings.begin());
        siblings.erase(place);
        std::vector<tree_node> doomed{node};
        while (!doomed.empty())
        {
            const auto next = doomed.back();
            doomed.pop_back();
            const auto& below = nodes_.at(next).children;
            doomed.insert(doomed.end(), below.begin(), below.end());
            nodes_.erase(next);
        }
        this->rows_removed(parent, index, 1);
    }
    void set(tree_node node, int column, T value)
    {
        nodes_.at(node).cells[static_cast<std::size_t>(column)] =
            std::move(value);
        this->data_changed(node, column, column);
    }
    void clear()
    {
        nodes_.clear();
        nodes_[root_node] = {};
        this->model_reset();
    }

private:
    struct record
    {
        tree_node parent{root_node};
        std::vector<tree_node> children;
        std::vector<T> cells;
    };

    int columns_;
    tree_node last_node_{root_node};
    std::unordered_map<tree_node, record> nodes_;
};

// What a delegate of a tree_view shows.
template <typename T>
struct tree_item
{
    T value{};
    // Number of nodes above this one.
    int depth{};
    bool expanded{};
    bool has_children{};
};

namespace detail {

// The rows of a tree that are not below a collapsed one.
template <typename T>
class flat_tree_model : public table_model<tree_item<T>>
{
public:
    explicit flat_tree_model(tracking_ptr<tree_model<T>> tree)
        : tree_{std::move(tree)}
    {
        if (!tree_)
        {
            return;
        }
        connections_.push_back(tree_.before_destroyed().connect([this] {
            tree_ = {};
            rebuild();
        }));
        connections_.push_back(
            tree_->model_reset.connect([this] { rebuild(); }));
        connections_.push_back(tree_->rows_inserted.connect(
            [this](tree_node parent, int first, int count) {
                on_inserted(parent, first, count);
            }));
        connections_.push_back(tree_->rows_removed.connect(
            [this](tree_node parent, int first, int count) {
                on_removed(parent, first, count);
            }));
        connections_.push_back(tree_->data_changed.connect(
            [this](tree_node node, int first, int last) {
                if (const int row = row_of(node); row >= 0)
                {
                    this->data_changed(row, first, row, last);
                }
            }));
        lines_ = lines_below(root_node, 0);
    }

    int rows() const override { return static_cast<int>(lines_.size()); }
    int columns() const override { return tree_ ? tree_->columns() : 0; }
    tree_item<T> at(int row, int column) const override
    {
        const auto& shown = line_at(row);
        return {tree_->at(shown.node, column), shown.depth, is_expanded(row),
                shown.has_children};
    }

    bool contains(int row) const { return row >= 0 && row < rows(); }
    tree_node node_at(int row) const { return line_at(row).node; }
    int depth(int row) const { return line_at(row).depth; }
    bool has_children(int row) const { return line_at(row).has_children; }
    bool is_expanded(int row) const
    {
        return line_at(row).has_children &&
               expanded_.contains(line_at(row).node);
    }
    int row_of(tree_node node) const
    {
        const auto found = std::ranges::find(lines_, node, &line::node);
        return found == lines_.end() ? -1
                                     : static_cast<int>(found - lines_.begin());
    }
    // The row after everything shown below this one.
    int end_of(int row) const
    {
        int end = row + 1;
        while (end < rows() && line_at(end).depth > line_at(row).depth)
        {
            ++end;
        }
        return end;
    }

    // Expands a row and, with a depth above 1, that many levels; -1 for all.
    void expand(int row, int levels)
    {
        if (levels != 1)
        {
            collapse(row, false);
            mark(line_at(row).node, levels);
        }
        if (is_expanded(row) && end_of(row) > row + 1)
        {
            return;
        }
        expanded_.insert(line_at(row).node);
        show_children(row);
    }

    void collapse(int row, bool recursively)
    {
        const auto node = line_at(row).node;
        const int end = end_of(row);
        expanded_.erase(node);
        if (recursively)
        {
            forget(node);
        }
        if (end > row + 1)
        {
            lines_.erase(lines_.begin() + row + 1, lines_.begin() + end);
            this->rows_removed(row + 1, end - row - 1);
        }
        announce(row);
    }

    void collapse_all()
    {
        expanded_.clear();
        lines_ = lines_below(root_node, 0);
        this->model_reset();
    }
    void expand_all(int levels)
    {
        mark(root_node, levels < 0 ? -1 : levels + 1);
        lines_ = lines_below(root_node, 0);
        this->model_reset();
    }

    // Row of the node after expanding everything above it, or -1.
    std::vector<tree_node> ancestors(tree_node node) const
    {
        std::vector<tree_node> result;
        while (tree_ && node != root_node)
        {
            node = tree_->parent(node);
            if (node != root_node)
            {
                result.insert(result.begin(), node);
            }
        }
        return result;
    }

private:
    struct line
    {
        tree_node node{};
        int depth{};
        bool has_children{};
    };

    const line& line_at(int row) const
    {
        return lines_[static_cast<std::size_t>(row)];
    }

    void announce(int row) { this->data_changed(row, 0, row, columns() - 1); }

    // Marks nodes as expanded without showing anything.
    void mark(tree_node top, int levels)
    {
        std::vector<std::pair<tree_node, int>> pending{{top, levels}};
        while (!pending.empty())
        {
            const auto [node, left] = pending.back();
            pending.pop_back();
            const int count = left == 0 ? 0 : tree_->child_count(node);
            if (count > 0 && node != root_node)
            {
                expanded_.insert(node);
            }
            for (int index = 0; index < count; ++index)
            {
                pending.emplace_back(tree_->child(node, index),
                                     left < 0 ? -1 : left - 1);
            }
        }
    }

    void forget(tree_node top)
    {
        std::vector<tree_node> pending{top};
        while (!pending.empty())
        {
            const auto node = pending.back();
            pending.pop_back();
            expanded_.erase(node);
            for (int index = 0; index < tree_->child_count(node); ++index)
            {
                pending.push_back(tree_->child(node, index));
            }
        }
    }

    // Lines of `count` children from `first` on, with what is expanded below.
    std::vector<line> lines_below(tree_node parent, int depth, int first = 0,
                                  int count = -1) const
    {
        std::vector<line> result;
        if (!tree_)
        {
            return result;
        }
        std::vector<std::pair<tree_node, int>> pending;
        const auto push = [&](tree_node node, int at, int from, int until) {
            while (until > from)
            {
                pending.emplace_back(tree_->child(node, --until), at);
            }
        };
        push(parent, depth, first,
             count < 0 ? tree_->child_count(parent) : first + count);
        while (!pending.empty())
        {
            const auto [node, at] = pending.back();
            pending.pop_back();
            const int below = tree_->child_count(node);
            result.push_back({node, at, below > 0});
            if (below > 0 && expanded_.contains(node))
            {
                push(node, at + 1, 0, below);
            }
        }
        return result;
    }

    void show_children(int row)
    {
        auto added = lines_below(line_at(row).node, line_at(row).depth + 1);
        const int count = static_cast<int>(added.size());
        lines_.insert(lines_.begin() + row + 1, added.begin(), added.end());
        if (count > 0)
        {
            this->rows_inserted(row + 1, count);
        }
        announce(row);
    }

    void rebuild()
    {
        expanded_.clear();
        lines_ = lines_below(root_node, 0);
        this->model_reset();
    }

    // First line of the child with this index, among the lines of its parent.
    int line_of_child(int parent_row, int index) const
    {
        int row = parent_row + 1;
        while (index > 0 && row < rows())
        {
            row = end_of(row);
            --index;
        }
        return row;
    }

    void on_inserted(tree_node parent, int first, int count)
    {
        const int parent_row = parent == root_node ? -1 : row_of(parent);
        if (parent != root_node && parent_row < 0)
        {
            return;
        }
        if (parent != root_node)
        {
            const bool leaf = !line_at(parent_row).has_children;
            lines_[static_cast<std::size_t>(parent_row)].has_children = true;
            if (leaf)
            {
                expanded_.erase(parent);
                announce(parent_row);
            }
            if (!is_expanded(parent_row))
            {
                return;
            }
        }
        const int depth = parent_row < 0 ? 0 : line_at(parent_row).depth + 1;
        const int row = line_of_child(parent_row, first);
        auto added = lines_below(parent, depth, first, count);
        const int size = static_cast<int>(added.size());
        lines_.insert(lines_.begin() + row, added.begin(), added.end());
        this->rows_inserted(row, size);
    }

    void on_removed(tree_node parent, int first, int count)
    {
        const int parent_row = parent == root_node ? -1 : row_of(parent);
        if (parent != root_node && parent_row < 0)
        {
            return;
        }
        const bool shown = parent == root_node || is_expanded(parent_row);
        if (shown)
        {
            const int begin = line_of_child(parent_row, first);
            const int end = line_of_child(begin - 1, count);
            for (int row = begin; row < end; ++row)
            {
                expanded_.erase(line_at(row).node);
            }
            lines_.erase(lines_.begin() + begin, lines_.begin() + end);
            this->rows_removed(begin, end - begin);
        }
        if (parent != root_node && tree_->child_count(parent) == 0)
        {
            lines_[static_cast<std::size_t>(parent_row)].has_children = false;
            expanded_.erase(parent);
            announce(parent_row);
        }
    }

    tracking_ptr<tree_model<T>> tree_;
    std::vector<line> lines_;
    std::unordered_set<tree_node> expanded_;
    std::vector<scoped_connection> connections_;
};

} // namespace detail

} // namespace circle
