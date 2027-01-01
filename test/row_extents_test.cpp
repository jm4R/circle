#include <catch2/catch.hpp>

#include "private/row_extents.hpp"

#include <algorithm>
#include <random>
#include <vector>

using circle::detail::row_extents;

TEST_CASE("fixed rows need no measuring")
{
    row_extents rows;
    rows.set_fixed_size(20);
    rows.set_spacing(5);
    rows.reset(1000000);
    rows.measure(3, 100);
    REQUIRE(rows.is_fixed());
    REQUIRE(rows.offset(999999) == 25.0 * 999999);
    REQUIRE(rows.total() == 25.0 * 1000000 - 5);
    REQUIRE(rows.row_at(-5) == 0);
    REQUIRE(rows.row_at(24) == 0);
    REQUIRE(rows.row_at(25) == 1);
    REQUIRE(rows.row_at(1e12) == 999999);
    rows.reset(0);
    REQUIRE(rows.total() == 0);
    REQUIRE(rows.row_at(0) == -1);
}

TEST_CASE("measured rows match a plain sum after random changes")
{
    std::mt19937 random{7};
    const auto pick = [&](int limit) {
        return std::uniform_int_distribution{0, limit}(random);
    };
    row_extents rows;
    rows.set_spacing(3);
    rows.reset(50);
    std::vector<double> sizes(50, -1);
    double estimate = 40;
    for (int step = 0; step < 2000; ++step)
    {
        const int size = static_cast<int>(sizes.size());
        switch (pick(6))
        {
        case 0:
        {
            const int first = pick(1) ? size : pick(size);
            const int count = pick(6);
            rows.insert(first, count);
            sizes.insert(sizes.begin() + first, count, -1);
            break;
        }
        case 1:
        {
            const int first = pick(size);
            const int count =
                pick(1) ? size - first : pick(std::min(6, size - first));
            rows.erase(first, count);
            sizes.erase(sizes.begin() + first, sizes.begin() + first + count);
            break;
        }
        case 2:
        {
            rows.update_estimate();
            double sum = 0;
            int known = 0;
            for (const double value : sizes)
            {
                sum += value < 0 ? 0 : value;
                known += value < 0 ? 0 : 1;
            }
            estimate = known > 0 ? sum / known : estimate;
            break;
        }
        case 3:
            if (size > 1)
            {
                const int count = 1 + pick(size - 2);
                const int from = pick(size - count);
                const int to = pick(size - count);
                rows.move(from, to, count);
                std::vector<double> part(sizes.begin() + from,
                                         sizes.begin() + from + count);
                sizes.erase(sizes.begin() + from, sizes.begin() + from + count);
                sizes.insert(sizes.begin() + to, part.begin(), part.end());
            }
            break;
        default:
            if (size > 0)
            {
                const int index = pick(size - 1);
                sizes[index] = pick(100);
                rows.measure(index, sizes[index]);
            }
        }

        const int count = static_cast<int>(sizes.size());
        REQUIRE(rows.count() == count);
        const int probe = pick(count);
        double offset = 0;
        bool measured = true;
        for (int index = 0; index < probe; ++index)
        {
            offset += (sizes[index] < 0 ? estimate : sizes[index]) + 3;
            measured = measured && sizes[index] >= 0;
        }
        REQUIRE(rows.offset(probe) == Approx(offset));
        REQUIRE(rows.all_measured_before(probe) == measured);
        if (probe < count)
        {
            REQUIRE(rows.row_at(rows.offset(probe) + 0.01) == probe);
        }
    }
}
