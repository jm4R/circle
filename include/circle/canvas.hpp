#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/shape_path.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace circle {

// QML CanvasGradient, in the coordinates in effect when it is drawn.
class CIRCLE_API canvas_gradient
{
public:
    struct color_stop
    {
        float position{};
        circle::color color;
    };

    static canvas_gradient linear(float x0, float y0, float x1, float y1);
    static canvas_gradient radial(float x0, float y0, float r0, float x1,
                                  float y1, float r1);

    // Position from 0 to 1. Returns the gradient, to chain calls.
    canvas_gradient& add_color_stop(float position, circle::color color);

private:
    friend class context_2d;
    canvas_gradient() = default;

    point start_;
    point end_;
    float start_radius_{};
    float end_radius_{};
    bool radial_{};
    std::vector<color_stop> stops_;
};

using canvas_style = std::variant<color, canvas_gradient>;

struct canvas_font
{
    // Empty for the default font.
    std::string family;
    int pixel_size{10};
    font_weight weight{font_weight::normal};
    bool italic{};
};

enum class canvas_text_align
{
    start,
    end,
    left,
    right,
    center,
};

enum class canvas_text_baseline
{
    alphabetic,
    top,
    hanging,
    middle,
    ideographic,
    bottom,
};

// The part of context_2d that save() and restore() keep.
struct canvas_state
{
    canvas_style fill_style{black};
    canvas_style stroke_style{black};
    float line_width{1};
    shape_path::cap_style_t line_cap{shape_path::flat_cap};
    shape_path::join_style_t line_join{shape_path::miter_join};
    float miter_limit{10};
    // Lengths of dashes and gaps in line widths, as in QML; empty for a solid
    // line.
    std::vector<float> line_dash;
    float line_dash_offset{};
    float global_alpha{1};
    shape_path::fill_rule_t fill_rule{shape_path::winding_fill};
    canvas_font font;
    canvas_text_align text_align{canvas_text_align::start};
    canvas_text_baseline text_baseline{canvas_text_baseline::alphabetic};
};

// Drawing commands of canvas::paint, as in QML Context2D: a current path is
// built from the *_to() calls and shapes, then filled or stroked. Angles are in
// radians and grow clockwise.
class CIRCLE_API context_2d : public canvas_state
{
public:
    ~context_2d();
    context_2d(const context_2d&) = delete;
    context_2d& operator=(const context_2d&) = delete;

    void save();
    void restore();

    void translate(float x, float y);
    void scale(float x, float y);
    void rotate(float angle);
    void shear(float horizontal, float vertical);
    // Multiplies by the matrix (a c e / b d f / 0 0 1).
    void transform(float a, float b, float c, float d, float e, float f);
    void set_transform(float a, float b, float c, float d, float e, float f);
    void reset_transform();

    void begin_path();
    void close_path();
    void move_to(float x, float y);
    void line_to(float x, float y);
    void quadratic_curve_to(float control_x, float control_y, float x, float y);
    void bezier_curve_to(float control1_x, float control1_y, float control2_x,
                         float control2_y, float x, float y);
    void arc(float x, float y, float radius, float start_angle, float end_angle,
             bool anticlockwise = false);
    void arc_to(float x1, float y1, float x2, float y2, float radius);
    void rect(float x, float y, float width, float height);
    void rounded_rect(float x, float y, float width, float height,
                      float x_radius, float y_radius);
    // Inside the given rectangle, as in QML and unlike in HTML.
    void ellipse(float x, float y, float width, float height);

    void fill();
    void stroke();
    // Limits what follows, until restore(), to the current path.
    void clip();
    bool is_point_in_path(float x, float y) const;

    void fill_rect(float x, float y, float width, float height);
    void stroke_rect(float x, float y, float width, float height);
    // Makes the rectangle transparent again.
    void clear_rect(float x, float y, float width, float height);

    void fill_text(const std::string& text, float x, float y);
    void stroke_text(const std::string& text, float x, float y);
    float measure_text(const std::string& text) const;

private:
    friend class canvas;
    struct impl;
    explicit context_2d(std::unique_ptr<impl> state);
    void draw_text(const std::string& text, float x, float y, bool outline);

    std::unique_ptr<impl> impl_;
};

// Draws with your own function, like QML Canvas. The drawing is kept as
// commands, so it stays sharp when scaled. Unlike in QML, every paint starts
// from an empty canvas.
class CIRCLE_API canvas : public item
{
public: /*properties*/
    property<bool> antialiasing{true};

public: /*signals*/
    // Emitted before the next frame after request_paint(), after a change of
    // size and for the first frame.
    signal<context_2d&> paint;

public:
    canvas();
    ~canvas() override;

    void request_paint();

protected:
    void polish() override;
    void draw(gfx::context ctx) override;

private:
    struct recording;
    std::unique_ptr<recording> recording_;
    bool paint_requested_{true};
};

} // namespace circle
