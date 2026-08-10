#pragma once

#include <circle/reactive/signal.hpp>

#include <vector>

namespace circle {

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
    signal<int, int> data_changed;  // (first, last)
    signal<> model_reset;
};

template <typename T>
class vector_model : public list_model<T>
{
public:
    vector_model() = default;
    explicit vector_model(std::vector<T> data) : data_(std::move(data)) {}

    int size() const override { return static_cast<int>(data_.size()); }
    const T& at(int index) const override { return data_[index]; }

    void append(T value)
    {
        data_.push_back(std::move(value));
        this->rows_inserted(static_cast<int>(data_.size()) - 1, 1);
    }

    void insert(int index, T value)
    {
        data_.insert(data_.begin() + index, std::move(value));
        this->rows_inserted(index, 1);
    }

    void remove(int index, int count = 1)
    {
        data_.erase(data_.begin() + index, data_.begin() + index + count);
        this->rows_removed(index, count);
    }

    void set(int index, T value)
    {
        data_[index] = std::move(value);
        this->data_changed(index, index);
    }

    void clear()
    {
        data_.clear();
        this->model_reset();
    }

    void reset(std::vector<T> data)
    {
        data_ = std::move(data);
        this->model_reset();
    }

    const std::vector<T>& data() const { return data_; }

    T& operator[](int index) { return data_[index]; }
    const T& operator[](int index) const { return data_[index]; }

private:
    std::vector<T> data_;
};

} // namespace circle
