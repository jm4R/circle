#pragma once

#include <circle/reactive/signal.hpp>

#include <algorithm>
#include <type_traits>
#include <vector>

namespace circle {

namespace detail {
// Index of a row after rows_moved(from, to, count).
constexpr int moved_row_index(int index, int from, int to, int count)
{
    if (index >= from && index < from + count)
    {
        return index - from + to;
    }
    const int without = index < from ? index : index - count;
    return without < to ? without : without + count;
}
} // namespace detail

template <typename T>
class list_model
{
public:
    using value_type = T;

    virtual ~list_model() = default;

    virtual int size() const = 0;
    virtual const T& at(int index) const = 0;

    signal<int, int> rows_inserted; // (first, count)
    signal<int, int> rows_removed;  // (first, count)
    // (first, destination, count): the rows starting at first are now the ones
    // starting at destination.
    signal<int, int, int> rows_moved;
    signal<int, int> data_changed; // (first, last)
    signal<> model_reset;
};

template <typename T>
class vector_model : public list_model<T>
{
    // std::vector<bool> packs bits, so its elements cannot be returned by
    // reference; bool values are stored in a box instead.
    struct boxed
    {
        T value;
    };
    static constexpr bool packed = std::is_same_v<T, bool>;
    using element = std::conditional_t<packed, boxed, T>;

    static const T& unbox(const element& value)
    {
        if constexpr (packed)
        {
            return value.value;
        }
        else
        {
            return value;
        }
    }
    static T& unbox(element& value)
    {
        if constexpr (packed)
        {
            return value.value;
        }
        else
        {
            return value;
        }
    }
    static element wrap(T value)
    {
        if constexpr (packed)
        {
            return element{value};
        }
        else
        {
            return value;
        }
    }
    static std::vector<element> box(std::vector<T> values)
    {
        if constexpr (packed)
        {
            return std::vector<element>(values.begin(), values.end());
        }
        else
        {
            return values;
        }
    }

public:
    vector_model() = default;
    explicit vector_model(std::vector<T> data) : data_(box(std::move(data))) {}

    int size() const override { return static_cast<int>(data_.size()); }
    const T& at(int index) const override { return unbox(data_[index]); }

    void append(T value)
    {
        data_.push_back(wrap(std::move(value)));
        this->rows_inserted(static_cast<int>(data_.size()) - 1, 1);
    }

    void insert(int index, T value)
    {
        data_.insert(data_.begin() + index, wrap(std::move(value)));
        this->rows_inserted(index, 1);
    }

    void remove(int index, int count = 1)
    {
        data_.erase(data_.begin() + index, data_.begin() + index + count);
        this->rows_removed(index, count);
    }

    // Moves rows, so that the first of them ends up at `to`. Views keep their
    // delegates.
    void move(int from, int to, int count = 1)
    {
        if (from == to || count <= 0)
        {
            return;
        }
        const auto begin = data_.begin();
        if (from < to)
        {
            std::rotate(begin + from, begin + from + count, begin + to + count);
        }
        else
        {
            std::rotate(begin + to, begin + from, begin + from + count);
        }
        this->rows_moved(from, to, count);
    }

    void set(int index, T value)
    {
        unbox(data_[index]) = std::move(value);
        this->data_changed(index, index);
    }

    // Changes a row in place with change(row) and tells the views.
    template <typename Change>
    void update(int index, Change&& change)
    {
        std::forward<Change>(change)(unbox(data_[index]));
        this->data_changed(index, index);
    }

    void clear()
    {
        data_.clear();
        this->model_reset();
    }

    void reset(std::vector<T> data)
    {
        data_ = box(std::move(data));
        this->model_reset();
    }

    // Not available for bool, whose values are boxed.
    template <typename U = T,
              std::enable_if_t<!std::is_same_v<U, bool>, int> = 0>
    const std::vector<T>& data() const
    {
        return data_;
    }

    const T& operator[](int index) const { return unbox(data_[index]); }

protected:
    // For a derived model that changes several rows and then emits
    // data_changed() for all of them.
    T& row(int index) { return unbox(data_[index]); }

private:
    std::vector<element> data_;
};

} // namespace circle
