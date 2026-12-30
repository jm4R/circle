#pragma once

#include <circle/item.hpp>
#include <circle/texture.hpp>

class SkCanvas;

namespace circle::detail {

// Whole pixels covering a logical length.
int pixel_count(float length, float device_pixel_ratio);

// The area grown to whole pixels. Effect passes work on such areas, so that a
// pass at the source's own scale copies pixels instead of resampling them.
rect pixel_aligned(rect area, float device_pixel_ratio);

// A texture of an entire item, given the bounds it covers pixel for pixel. A
// texture of another resolution is stretched over the item instead.
gfx::texture cover_item(gfx::texture texture, size item_size,
                        float device_pixel_ratio);

// Where a texture of an entire item lands when the item fills the target. An
// item without a size may still provide a texture, which then fills the target.
rect stretched(const gfx::texture& texture, const item& source, rect target);

inline rect scaled(rect area, float sx, float sy)
{
    return {area.x * sx, area.y * sy, area.width * sx, area.height * sy};
}

class source_layer
{
public:
    gfx::texture get(item& source, gfx::context ctx, rect area = {},
                     size resolution = {}, bool live = true,
                     bool recursive = false,
                     bool preserve_frozen_texture = false);
    void schedule_update() { requested_ = true; }
    void clear();

private:
    item_ptr source_;
    gfx::texture texture_;
    size resolution_;
    float pixel_ratio_{1.f};
    std::uint64_t revision_{};
    bool requested_{true};
    bool capturing_{};
};

void draw_texture(gfx::context ctx, const gfx::texture& texture,
                  rect destination, bool smooth);

// Moves the canvas origin to the nearest whole pixel, unless the canvas is
// rotated or scaled and the content has to be resampled anyway.
void snap_origin_to_pixel(SkCanvas& canvas, float device_pixel_ratio);

// Draws the output of an effect pass. Unlike Qt, a fractional position does not
// blur it.
void draw_effect(gfx::context ctx, const gfx::texture& output, rect area);

} // namespace circle::detail
