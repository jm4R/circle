#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/theme_follower.hpp>
#include <circle/text.hpp>

namespace circle {

class CIRCLE_API label : public text
{
public:
    label();

protected:
    void on_theme_changed() override;

private:
    detail::theme_follower<circle::color> themed_color_{color};
    detail::theme_follower<int> themed_pixel_size_{font.pixel_size};
    detail::theme_follower<std::string> themed_font_family_{font.family};
    detail::theme_follower<font_weight> themed_font_weight_{font.weight};
};

} // namespace circle
