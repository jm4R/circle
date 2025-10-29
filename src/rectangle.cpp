#include <circle/rectangle.hpp>

#include <private/circle_sdl.hpp>

namespace circle {

rectangle::rectangle()
{
    redraw_on(color, radius, antialiasing, gradient, border_color,
              border_width);
}

void rectangle::draw(sdl::context ctx)
{
    if (border_width == 0)
    {
        draw_impl(ctx, dims{render_x(), render_y(), width, height, radius});
    }
    else
    {
        draw_with_border(ctx,
                         dims{render_x(), render_y(), width, height, radius});
    }
}

void rectangle::draw_impl(sdl::context ctx, dims d)
{
    const auto& g = *gradient;
    if (g.orientation() == gradient::none)
        draw_simple(ctx, color, d);
    else if (d.r > 0)
        draw_gradient_with_radius(ctx, d);
    else if (g.orientation() == gradient::vertical)
        draw_gradient_vertical(ctx, d);
    else // if (gradient_->orientation() == gradient::horizontal)
        draw_gradient_horizontal(ctx, d);
}

void rectangle::draw_simple(sdl::context& ctx, circle::color c, dims d)
{
    sdl::set_color(ctx, c.r, c.g, c.b, c.a);
    if (d.r > 0)
    {
        draw_color_with_radius(ctx, c, d);
    }
    else
    {
        sdl::draw_rectangle_filled(ctx, d.x, d.y, d.w, d.h);
    }
}

void rectangle::draw_gradient_vertical(sdl::context& ctx, dims d)
{
    const auto& stops = gradient.get().stops();

    if (stops.size() == 0)
        return draw_simple(ctx, white, d);
    if (stops.size() == 1)
        return draw_simple(ctx, stops.begin()->color, d);

    auto prev_stop = *stops.begin();
    if (d.h * prev_stop.position > 0)
    {
        sdl::set_color(ctx, prev_stop.color.r, prev_stop.color.g,
                       prev_stop.color.b, prev_stop.color.a);
        sdl::draw_rectangle_filled(ctx, d.x, d.y, d.w,
                                   d.h * prev_stop.position);
    }

    bool first = true;
    for (const auto& s : stops)
    {
        if (first)
        {
            first = false;
            continue;
        }
        const unit start = d.h * prev_stop.position;
        const unit stop = d.h * s.position;
        const auto& c1 = prev_stop.color;
        const auto& c2 = s.color;
        sdl::draw_gradient(ctx, d.x, d.y + start, d.w, stop - start, c1.r, c1.g,
                           c1.b, c1.a, c2.r, c2.g, c2.b, c2.a, true);
        prev_stop = s;
    }

    if (d.h * prev_stop.position < d.h)
    {
        sdl::set_color(ctx, prev_stop.color.r, prev_stop.color.g,
                       prev_stop.color.b, prev_stop.color.a);
        sdl::draw_rectangle_filled(ctx, d.x, d.y + d.h * prev_stop.position,
                                   d.w, d.h - d.h * prev_stop.position + 1);
    }
}

void rectangle::draw_gradient_horizontal(sdl::context& ctx, dims d)
{
    const auto& stops = gradient.get().stops();

    if (stops.size() == 0)
        return draw_simple(ctx, white, d);
    if (stops.size() == 1)
        return draw_simple(ctx, stops.begin()->color, d);

    auto prev_stop = *stops.begin();
    if (d.w * prev_stop.position > 0)
    {
        sdl::set_color(ctx, prev_stop.color.r, prev_stop.color.g,
                       prev_stop.color.b, prev_stop.color.a);
        sdl::draw_rectangle_filled(ctx, d.x, d.y, d.w * prev_stop.position,
                                   d.h);
    }

    bool first = true;
    for (const auto& s : stops)
    {
        if (first)
        {
            first = false;
            continue;
        }
        const unit start = d.w * prev_stop.position;
        const unit stop = d.w * s.position;
        const auto& c1 = prev_stop.color;
        const auto& c2 = s.color;
        sdl::draw_gradient(ctx, d.h + start, d.y, stop - start, d.h, c1.r, c1.g,
                           c1.b, c1.a, c2.r, c2.g, c2.b, c2.a, false);
        prev_stop = s;
    }

    if (d.w * prev_stop.position < d.w)
    {
        sdl::set_color(ctx, prev_stop.color.r, prev_stop.color.g,
                       prev_stop.color.b, prev_stop.color.a);
        sdl::draw_rectangle_filled(ctx, d.x + d.w * prev_stop.position, d.y,
                                   d.w - d.w * prev_stop.position + 1, d.h);
    }
}

void rectangle::draw_gradient_with_radius(sdl::context& ctx, dims d)
{
    if (d.w == 0 || d.h == 0)
        return;
    sdl::context texture;
    sdl::texture_init(texture, ctx, d.w, d.h);

    if (gradient.get().orientation() == gradient::vertical)
        draw_gradient_vertical(texture, dims{0, 0, d.w, d.h, d.r});
    else // if (gradient_->orientation() == gradient::horizontal)
        draw_gradient_horizontal(texture, dims{0, 0, d.w, d.h, d.r});

    sdl::context mask;
    sdl::texture_init(mask, ctx, d.w, d.h);
    sdl::set_color(mask, 0, 0, 0, 0x00);
    sdl::clear(mask);
    sdl::set_color(mask, 0, 0, 0, 0xff);
    sdl::draw_rectangle_filled_rounded(mask, 0, 0, d.w, d.h, d.r, antialiasing);

    sdl::apply_alpha_mask(texture, mask);
    sdl::draw_texture(ctx, texture, d.x, d.y, d.w, d.h);

    sdl::texture_destroy(texture);
    sdl::texture_destroy(mask);
}

void rectangle::draw_color_with_radius(sdl::context& ctx, circle::color c,
                                       dims d)
{
    if (d.w == 0 || d.h == 0)
        return;
    sdl::context texture;
    sdl::texture_init(texture, ctx, d.w, d.h);
    sdl::set_color(texture, 0xff, 0xff, 0xff, 0x00);
    sdl::clear(texture);
    sdl::set_color(ctx, c.r, c.g, c.b, c.a);
    sdl::draw_rectangle_filled_rounded(texture, 0, 0, d.w, d.h, d.r,
                                       antialiasing);
    sdl::draw_texture(ctx, texture, d.x, d.y, d.w, d.h);
    sdl::texture_destroy(texture);
}

void rectangle::draw_with_border(sdl::context ctx, dims d)
{
    if (d.w == 0 || d.h == 0)
        return;

    auto outside_dims = dims{
        .x = 0,
        .y = 0,
        .w = d.w,
        .h = d.h,
        .r = d.r,
    };

    sdl::context border;
    sdl::texture_init(border, ctx, d.w, d.h);
    sdl::set_color(border, 0xff, 0xff, 0xff, 0x00);
    sdl::clear(border);
    if (!border_color->is_transparent())
    {
        draw_simple(border, border_color, outside_dims);
    }

    auto inside_dims = dims{
        .x = border_width,
        .y = border_width,
        .w = d.w - 2 * border_width,
        .h = d.h - 2 * border_width,
        .r = d.r - border_width,
    };

    sdl::context inside;
    sdl::texture_init(inside, ctx, d.w, d.h);
    sdl::set_color(inside, 0xff, 0xff, 0xff, 0x00);
    sdl::clear(inside);
    if (inside_dims.w > 0 && inside_dims.h > 0)
    {
        if (inside_dims.r < 0)
        {
            inside_dims.r = 0;
        }
        draw_simple(inside, white, inside_dims);
        sdl::apply_alpha_mask_inverted(border, inside);
        if (gradient->orientation() != gradient::none ||
            !color->is_transparent())
        {
            draw_impl(border, inside_dims);
        }
    }

    sdl::draw_texture(ctx, border, d.x, d.y, d.w, d.h);
    sdl::texture_destroy(border);
}

} // namespace circle