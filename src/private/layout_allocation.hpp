#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace circle::detail {

struct layout_axis_cell
{
    double minimum{}, preferred{}, maximum{}, extent{};
    int stretch{};
};

inline void allocate_layout_axis(std::vector<layout_axis_cell>& cells,
                                 double available,
                                 bool equal_default_growth = false)
{
    if (cells.empty())
    {
        return;
    }
    double minimum = 0, preferred = 0, maximum = 0, stretches = 0;
    for (const auto& cell : cells)
    {
        minimum += cell.minimum;
        preferred += cell.preferred;
        maximum += cell.maximum;
        stretches += std::max(0, cell.stretch);
    }
    available = std::max(available, minimum);
    std::vector<double> weights(cells.size());
    if (available < preferred)
    {
        const double available_growth = available - minimum;
        const double desired = preferred - minimum;
        double total = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            const double room = cells[i].preferred - cells[i].minimum;
            weights[i] = available_growth > 0
                             ? room * std::pow(available_growth / desired,
                                               room / desired)
                             : 0;
            total += weights[i];
        }
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            cells[i].extent =
                cells[i].minimum +
                (total > 0 ? available_growth * weights[i] / total : 0);
        }
        return;
    }
    const bool past_maximum = available > maximum;
    const double base = past_maximum ? maximum : preferred;
    double remaining = available - base;
    std::vector<bool> pending(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        auto& cell = cells[i];
        cell.extent = past_maximum ? cell.maximum : cell.preferred;
        if (remaining <= 0)
        {
            continue;
        }
        if (stretches == 0)
        {
            weights[i] =
                !equal_default_growth && cell.extent > 0 ? cell.extent : 1;
        }
        else if (cell.stretch == stretches)
        {
            weights[i] = 1;
        }
        else if (cell.stretch > 0)
        {
            // Qt eases into the stretch ratio from the preferred-size ratio.
            const double balance =
                std::max(cell.extent / cell.stretch,
                         (base - cell.extent) / (stretches - cell.stretch));
            const double horizon = 1.5 * stretches * balance - base;
            const double gain = 1.5 * cell.stretch * balance - cell.extent;
            const double progress =
                horizon > 0 ? std::min(1.0, remaining / horizon) : 1;
            weights[i] = horizon > 0 ? gain * progress * (2 - progress) : 1;
        }
        pending[i] =
            weights[i] > 0 && (past_maximum || cell.maximum > cell.extent);
    }
    for (std::size_t pass = 0; pass <= cells.size() && remaining > 0.001;
         ++pass)
    {
        double total = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            if (pending[i])
            {
                total += weights[i];
            }
        }
        if (total <= 0)
        {
            break;
        }
        const double proposed = remaining;
        bool capped = false;
        if (!past_maximum)
        {
            for (std::size_t i = 0; i < cells.size(); ++i)
            {
                if (!pending[i])
                {
                    continue;
                }
                const double capacity = cells[i].maximum - cells[i].extent;
                if (proposed * weights[i] / total >= capacity)
                {
                    remaining -= capacity;
                    cells[i].extent = cells[i].maximum;
                    pending[i] = false;
                    capped = true;
                }
            }
        }
        if (!capped)
        {
            for (std::size_t i = 0; i < cells.size(); ++i)
            {
                if (pending[i])
                {
                    cells[i].extent += remaining * weights[i] / total;
                }
            }
            remaining = 0;
        }
    }
    cells.back().extent += remaining;
}

} // namespace circle::detail
