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
// Byte range of text to underline (a mnemonic); start == end draws none.
struct text_underline
{
    std::size_t start{};
    std::size_t end{};
};

void draw_centered_text(gfx::context ctx, const std::string& text, color ink,
                        int pixel_size, float x, float y, float width,
                        float height, text_underline underline = {});
void draw_left_text(gfx::context ctx, const std::string& text, color ink,
                    int pixel_size, float x, float y, float height,
                    text_underline underline = {});
// Aligns each line within the width, 0 left to 1 right. Like the labels of Qt's
// Basic style, a single line that is too wide ends with an ellipsis, while
// several lines keep their start and overflow.
void draw_elided_text(gfx::context ctx, const std::string& text, color ink,
                      int pixel_size, float x, float y, float width,
                      float height, float alignment,
                      text_underline underline = {});
// Elided text of a control without an explicit alignment: a right-to-left
// label ends each line at `right`, any other starts at x.
void draw_label_text(gfx::context ctx, const std::string& text, color ink,
                     int pixel_size, float x, float right, float y,
                     float height, text_underline underline = {});
// Ends the text at `right`, measured with the real font.
void draw_right_text(gfx::context ctx, const std::string& text, color ink,
                     int pixel_size, float right, float y, float height);
// Width of text in the control font; estimated without a runtime.
unit measure_text_width(const std::string& text, int pixel_size);
// Baseline of the first line of a label centered in the given height;
// estimated without a runtime.
unit centered_text_baseline(const std::string& text, int pixel_size, unit y,
                            unit height);
// Height of all of a label's lines.
unit measure_text_height(const std::string& text, int pixel_size);
// Height a label's lines after the first add, as in Qt where "\n" breaks
// a control's text into lines.
unit extra_label_lines_height(const std::string& text, int pixel_size);
// A label's control height: the minimum plus the lines after the first, but
// never less than all of the label's lines, so a larger font also grows it.
unit label_control_height(const std::string& text, int pixel_size,
                          unit minimum);

} // namespace circle::detail
