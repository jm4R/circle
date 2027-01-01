#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/orientation.hpp>

#include <set>

namespace circle {

struct gradient_stop
{
    float position{};
    circle::color color{};

    friend bool operator==(const gradient_stop& left,
                           const gradient_stop& right)
    {
        return left.position == right.position && left.color == right.color;
    }

    friend bool operator<(const gradient_stop& left, const gradient_stop& right)
    {
        return left.position < right.position;
    }
};

// Paints nothing while it has no stops.
class CIRCLE_API gradient
{
public:
    using stops_t = std::set<gradient_stop>;

    gradient() = default;
    gradient(circle::orientation o, std::initializer_list<gradient_stop> stops);

    void add(gradient_stop stop);
    const stops_t& stops() const;

    void set_orientation(circle::orientation val);
    circle::orientation orientation() const;

    bool operator==(const gradient& other) const;

private:
    circle::orientation orientation_{circle::orientation::vertical};
    stops_t stops_;
};

} // namespace circle
