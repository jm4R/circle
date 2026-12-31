#pragma once

#include <vector>

namespace circle::detail {

// Sizes and positions of the rows of a view along its scrolling axis. Rows
// have either one fixed size or the sizes measured from their delegates;
// rows not measured yet count with an estimate.
class row_extents
{
public:
    int count() const { return count_; }
    bool is_fixed() const { return fixed_size_ > 0; }
    // A size above zero applies to every row; otherwise rows are measured.
    void set_fixed_size(double size);
    void set_spacing(double spacing) { spacing_ = spacing; }
    double spacing() const { return spacing_; }

    void reset(int count);
    void insert(int first, int count);
    void erase(int first, int count);
    void move(int from, int to, int count);
    // A negative size down to -spacing takes the row out completely.
    void measure(int index, double size);
    void forget(int index);
    bool is_measured(int index) const;
    // Makes the estimate the average of the measured rows, which moves the
    // rows that follow unmeasured ones.
    void update_estimate();
    bool all_measured_before(int index) const;

    double size(int index) const;
    // Start of a row; for index == count(), the end of the last row plus the
    // spacing.
    double offset(int index) const;
    double total() const;
    // Row at the position, limited to existing rows; the first one of several
    // rows without any size and -1 without rows.
    int row_at(double position) const;

private:
    static constexpr double unknown = -1e30;
    struct node
    {
        double size{};
        int measured{};
    };

    void rebuild();
    void append(int count);
    node prefix(int index) const;

    double fixed_size_{};
    double spacing_{};
    double estimate_{40};
    int count_{};
    std::vector<double> sizes_;
    // Fenwick tree of the measured sizes.
    std::vector<node> tree_{1};
};

} // namespace circle::detail
