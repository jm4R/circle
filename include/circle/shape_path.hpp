#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/gradient.hpp>
#include <circle/path_angle_arc.hpp>
#include <circle/path_line.hpp>

#include <initializer_list>
#include <utility>
#include <variant>
#include <vector>

namespace circle {

using path_element = std::variant<path_line, path_angle_arc>;

class CIRCLE_API shape_path
{
public:
    enum fill_rule_t
    {
        odd_even_fill,
        winding_fill
    };

    enum cap_style_t
    {
        flat_cap,
        square_cap,
        round_cap
    };

    enum join_style_t
    {
        miter_join,
        bevel_join,
        round_join
    };

    enum stroke_style_t
    {
        solid_line,
        dash_line
    };

public:
    unit start_x{};
    unit start_y{};
    circle::color fill_color{circle::white};
    circle::gradient fill_gradient;
    circle::color stroke_color{circle::white};
    unit stroke_width{1};
    fill_rule_t fill_rule{odd_even_fill};
    cap_style_t cap_style{square_cap};
    join_style_t join_style{bevel_join};
    unit miter_limit{2};
    stroke_style_t stroke_style{solid_line};
    unit dash_offset{};
    std::vector<unit> dash_pattern{4, 2};

public:
    shape_path() = default;
    shape_path(unit start_x, unit start_y,
               std::initializer_list<path_element> elements = {});

    shape_path& add(path_line element);
    shape_path& add(path_angle_arc element);

    const std::vector<path_element>& elements() const { return elements_; }

    bool operator==(const shape_path& other) const;

private:
    std::vector<path_element> elements_;
};

} // namespace circle
