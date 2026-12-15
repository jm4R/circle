#pragma once

#include <circle/export.hpp>

#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>

#include <cstdint>

namespace circle {

class linear_layout;

enum alignment_flag : std::uint32_t
{
    align_none = 0,
    align_left = 1u << 0,
    align_hcenter = 1u << 1,
    align_right = 1u << 2,
    align_top = 1u << 3,
    align_vcenter = 1u << 4,
    align_bottom = 1u << 5,
    align_baseline = 1u << 6,
    align_center = align_hcenter | align_vcenter
};

class CIRCLE_API layout_attached
{
public: /*properties*/
    property<std::uint32_t> alignment{align_none};
    property<bool> fill_width{false};
    property<bool> fill_height{false};

    property<unit> minimum_width{-1};
    property<unit> minimum_height{-1};
    property<unit> preferred_width{-1};
    property<unit> preferred_height{-1};
    property<unit> maximum_width{-1};
    property<unit> maximum_height{-1};

    property<unit> margins{0};
    property<unit> left_margin{-1};
    property<unit> top_margin{-1};
    property<unit> right_margin{-1};
    property<unit> bottom_margin{-1};

    property<int> horizontal_stretch_factor{-1};
    property<int> vertical_stretch_factor{-1};

    property<int> row{-1};
    property<int> column{-1};
    property<int> row_span{1};
    property<int> column_span{1};

public:
    layout_attached();
    layout_attached(const layout_attached&) = delete;
    layout_attached& operator=(const layout_attached&) = delete;

    unit effective_left_margin() const;
    unit effective_top_margin() const;
    unit effective_right_margin() const;
    unit effective_bottom_margin() const;
    // maximum_width/height when set, otherwise the maximum a nested layout
    // derives from its children as in Qt Quick Layouts; -1 when unbounded.
    unit effective_maximum_width() const;
    unit effective_maximum_height() const;

private:
    friend class linear_layout;
    friend class grid_layout;
    friend class stack_layout;
    signal<>& changed() { return changed_; }
    unit effective_minimum_width() const;
    unit effective_minimum_height() const;
    void set_derived_minimum(unit width, unit height);
    void set_derived_maximum(unit width, unit height);

    signal<> changed_;
    unit derived_minimum_width_{};
    unit derived_minimum_height_{};
    unit derived_maximum_width_{-1};
    unit derived_maximum_height_{-1};
};

using layout = layout_attached;

constexpr std::uint32_t operator|(alignment_flag lhs, alignment_flag rhs)
{
    return static_cast<std::uint32_t>(lhs) | static_cast<std::uint32_t>(rhs);
}

} // namespace circle
