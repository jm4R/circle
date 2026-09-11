#pragma once

#include <circle/color.hpp>
#include <circle/geometry.hpp>
#include <circle/utils/gfx.hpp>

#include <string>

namespace circle::detail {

struct vertical_text_layout
{
    float top;
    float baseline;
    float height;
};

vertical_text_layout center_text_vertically(float ascent, float descent,
                                             float y, float height);

void fill_rounded_rect(gfx::context ctx, float x, float y, float width,
                       float height, float radius, color fill);
void stroke_rounded_rect(gfx::context ctx, float x, float y, float width,
                         float height, float radius, float stroke_width,
                         color stroke);
void draw_centered_text(gfx::context ctx, const std::string& text,
                        color ink, int pixel_size, float x, float y,
                        float width, float height);
void draw_left_text(gfx::context ctx, const std::string& text, color ink,
                    int pixel_size, float x, float y, float height);
unit text_width_hint(const std::string& text, int pixel_size);

} // namespace circle::detail
