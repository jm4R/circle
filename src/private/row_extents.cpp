#include "row_extents.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>

namespace circle::detail {

void row_extents::set_fixed_size(double size)
{
    fixed_size_ = std::max(0.0, size);
    reset(count_);
}

void row_extents::reset(int count)
{
    count_ = count;
    sizes_.assign(is_fixed() ? 0 : static_cast<std::size_t>(count), unknown);
    rebuild();
}

void row_extents::insert(int first, int count)
{
    const bool at_end = first == count_;
    count_ += count;
    if (is_fixed())
    {
        return;
    }
    if (at_end)
    {
        append(count);
        return;
    }
    sizes_.insert(sizes_.begin() + first, static_cast<std::size_t>(count),
                  unknown);
    rebuild();
}

void row_extents::append(int count)
{
    for (int added = 0; added < count; ++added)
    {
        sizes_.push_back(unknown);
        const auto index = sizes_.size();
        const auto covered = index & (~index + 1);
        node value;
        for (auto part = index - 1; part > index - covered; part &= part - 1)
        {
            value.size += tree_[part].size;
            value.measured += tree_[part].measured;
        }
        tree_.push_back(value);
    }
}

void row_extents::erase(int first, int count)
{
    count_ -= count;
    if (is_fixed())
    {
        return;
    }
    sizes_.erase(sizes_.begin() + first, sizes_.begin() + first + count);
    if (first == count_)
    {
        tree_.resize(sizes_.size() + 1);
        return;
    }
    rebuild();
}

void row_extents::move(int from, int to, int count)
{
    if (is_fixed())
    {
        return;
    }
    const auto begin = sizes_.begin();
    if (from < to)
    {
        std::rotate(begin + from, begin + from + count, begin + to + count);
    }
    else
    {
        std::rotate(begin + to, begin + from, begin + from + count);
    }
    rebuild();
}

void row_extents::rebuild()
{
    tree_.assign(sizes_.size() + 1, {});
    for (std::size_t index = 1; index < tree_.size(); ++index)
    {
        if (sizes_[index - 1] != unknown)
        {
            tree_[index].size += sizes_[index - 1];
            ++tree_[index].measured;
        }
        const auto parent = index + (index & (~index + 1));
        if (parent < tree_.size())
        {
            tree_[parent].size += tree_[index].size;
            tree_[parent].measured += tree_[index].measured;
        }
    }
}

void row_extents::measure(int index, double size)
{
    if (is_fixed() || index < 0 || index >= count_)
    {
        return;
    }
    size = std::max(-spacing_, size);
    auto& stored = sizes_[static_cast<std::size_t>(index)];
    if (stored == size)
    {
        return;
    }
    const bool measured = stored != unknown;
    const double difference = measured ? size - stored : size;
    stored = size;
    for (auto at = static_cast<std::size_t>(index) + 1; at < tree_.size();
         at += at & (~at + 1))
    {
        tree_[at].size += difference;
        tree_[at].measured += measured ? 0 : 1;
    }
}

void row_extents::forget(int index)
{
    if (!is_measured(index) || is_fixed())
    {
        return;
    }
    auto& stored = sizes_[static_cast<std::size_t>(index)];
    for (auto at = static_cast<std::size_t>(index) + 1; at < tree_.size();
         at += at & (~at + 1))
    {
        tree_[at].size -= stored;
        --tree_[at].measured;
    }
    stored = unknown;
}

bool row_extents::is_measured(int index) const
{
    return index >= 0 && index < count_ &&
           (is_fixed() || sizes_[static_cast<std::size_t>(index)] != unknown);
}

void row_extents::update_estimate()
{
    const auto all = prefix(count_);
    if (!is_fixed() && all.measured > 0)
    {
        estimate_ = all.size / all.measured;
    }
}

bool row_extents::all_measured_before(int index) const
{
    return is_fixed() || prefix(index).measured == index;
}

row_extents::node row_extents::prefix(int index) const
{
    node result;
    if (!is_fixed())
    {
        for (auto at = static_cast<std::size_t>(index); at > 0; at &= at - 1)
        {
            result.size += tree_[at].size;
            result.measured += tree_[at].measured;
        }
    }
    return result;
}

double row_extents::size(int index) const
{
    if (is_fixed())
    {
        return fixed_size_;
    }
    if (index < 0 || index >= count_)
    {
        return 0;
    }
    const double stored = sizes_[static_cast<std::size_t>(index)];
    return stored == unknown ? estimate_ : stored;
}

double row_extents::offset(int index) const
{
    if (is_fixed())
    {
        return index * (fixed_size_ + spacing_);
    }
    const auto before = prefix(std::clamp(index, 0, count_));
    return before.size + (index - before.measured) * estimate_ +
           index * spacing_;
}

double row_extents::total() const
{
    return count_ > 0 ? offset(count_) - spacing_ : 0;
}

int row_extents::row_at(double position) const
{
    if (count_ == 0)
    {
        return -1;
    }
    int found = 0;
    if (is_fixed())
    {
        const double pitch = fixed_size_ + spacing_;
        if (pitch <= 0)
        {
            return 0;
        }
        return static_cast<int>(
            std::clamp(position / pitch, 0.0, count_ - 1.0));
    }
    double start = 0;
    for (auto step = std::bit_floor(static_cast<unsigned>(count_)); step > 0;
         step /= 2)
    {
        const int next = found + static_cast<int>(step);
        if (next > count_)
        {
            continue;
        }
        const auto& part = tree_[static_cast<std::size_t>(next)];
        const double extent =
            part.size + (static_cast<int>(step) - part.measured) * estimate_ +
            static_cast<int>(step) * spacing_;
        if (start + extent < position)
        {
            start += extent;
            found = next;
        }
    }
    found = std::min(found, count_ - 1);
    const double pitch = size(found) + spacing_;
    return found + 1 < count_ && pitch > 0 && offset(found) + pitch <= position
               ? found + 1
               : found;
}

} // namespace circle::detail
