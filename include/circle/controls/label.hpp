#pragma once

#include <circle/export.hpp>

#include <circle/text.hpp>

namespace circle {

class CIRCLE_API label : public text
{
public:
    label();

protected:
    void on_theme_changed() override;

private:
    circle::color applied_color_;
    int applied_pixel_size_{-1};
};

} // namespace circle
