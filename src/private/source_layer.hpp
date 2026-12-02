#pragma once

#include <circle/item.hpp>
#include <circle/texture.hpp>

namespace circle::detail {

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

} // namespace circle::detail
