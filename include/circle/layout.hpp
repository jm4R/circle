#pragma once

#include <circle/export.hpp>

#include <circle/alignment.hpp>
#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>

#include <cstdint>

namespace circle {

class linear_layout;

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

} // namespace circle
