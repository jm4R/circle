#pragma once

#include <circle/list_model.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/reactive/signal.hpp>

#include <functional>
#include <utility>
#include <vector>

namespace circle {

template <typename T>
class table_model
{
public:
    using value_type = T;

    virtual ~table_model() = default;

    virtual int rows() const = 0;
    virtual int columns() const = 0;
    virtual T at(int row, int column) const = 0;

    signal<int, int> rows_inserted;    // (first, count)
    signal<int, int> rows_removed;     // (first, count)
    signal<int, int, int> rows_moved;  // as in list_model
    signal<int, int> columns_inserted; // (first, count)
    signal<int, int> columns_removed;  // (first, count)
    signal<int, int, int, int>
        data_changed; // (first row, first column, last row, last column)
    signal<> model_reset;
};

// A table that stores its cells. Rows are as long as the number of columns;
// missing cells are default values and further ones are dropped.
template <typename T>
class vector_table_model : public table_model<T>
{
public:
    explicit vector_table_model(int columns = 0,
                                std::vector<std::vector<T>> rows = {})
        : columns_{columns}, rows_{std::move(rows)}
    {
        for (auto& row : rows_)
        {
            row.resize(static_cast<std::size_t>(columns_));
        }
    }

    int rows() const override { return static_cast<int>(rows_.size()); }
    int columns() const override { return columns_; }
    T at(int row, int column) const override
    {
        return rows_[static_cast<std::size_t>(row)]
                    [static_cast<std::size_t>(column)];
    }

    void append_row(std::vector<T> row) { insert_row(rows(), std::move(row)); }
    void insert_row(int index, std::vector<T> row)
    {
        row.resize(static_cast<std::size_t>(columns_));
        rows_.insert(rows_.begin() + index, std::move(row));
        this->rows_inserted(index, 1);
    }
    void remove_rows(int first, int count = 1)
    {
        rows_.erase(rows_.begin() + first, rows_.begin() + first + count);
        this->rows_removed(first, count);
    }
    void insert_column(int index, const T& value = {})
    {
        for (auto& row : rows_)
        {
            row.insert(row.begin() + index, value);
        }
        ++columns_;
        this->columns_inserted(index, 1);
    }
    void remove_columns(int first, int count = 1)
    {
        for (auto& row : rows_)
        {
            row.erase(row.begin() + first, row.begin() + first + count);
        }
        columns_ -= count;
        this->columns_removed(first, count);
    }
    void set(int row, int column, T value)
    {
        rows_[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] =
            std::move(value);
        this->data_changed(row, column, row, column);
    }
    void clear()
    {
        rows_.clear();
        this->model_reset();
    }

private:
    int columns_{};
    std::vector<std::vector<T>> rows_;
};

// Shows a list_model as a table: every column is a function, or a member, of
// the row. Follows the changes of the list.
template <typename Row, typename T>
class list_table_model : public table_model<T>
{
public:
    using column = std::function<T(const Row&)>;

    list_table_model(tracking_ptr<list_model<Row>> list,
                     std::vector<column> columns)
        : list_{std::move(list)}, columns_{std::move(columns)}
    {
        if (!list_)
        {
            return;
        }
        connections_.push_back(list_.before_destroyed().connect([this] {
            list_ = {};
            this->model_reset();
        }));
        connections_.push_back(
            list_->rows_inserted.connect([this](int first, int count) {
                this->rows_inserted(first, count);
            }));
        connections_.push_back(
            list_->rows_removed.connect([this](int first, int count) {
                this->rows_removed(first, count);
            }));
        connections_.push_back(
            list_->rows_moved.connect([this](int from, int to, int count) {
                this->rows_moved(from, to, count);
            }));
        connections_.push_back(
            list_->data_changed.connect([this](int first, int last) {
                this->data_changed(first, 0, last, this->columns() - 1);
            }));
        connections_.push_back(
            list_->model_reset.connect([this] { this->model_reset(); }));
    }

    int rows() const override { return list_ ? list_->size() : 0; }
    int columns() const override { return static_cast<int>(columns_.size()); }
    T at(int row, int index) const override
    {
        return columns_[static_cast<std::size_t>(index)](list_->at(row));
    }

private:
    tracking_ptr<list_model<Row>> list_;
    std::vector<column> columns_;
    std::vector<scoped_connection> connections_;
};

} // namespace circle
