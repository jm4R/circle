#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {

struct multi_effect_impl;

class CIRCLE_API multi_effect : public item
{
private:
    property<bool> has_proxy_source_{false};
    property<rect> item_rect_;

public:
    property<item_ptr> source;
    property<bool> auto_padding_enabled{true};
    // Qt paddingRect stores left/top/right/bottom in x/y/width/height.
    property<rect> padding_rect;
    property<bool> blur_enabled{false};
    property<unit> blur{0};
    property<int> blur_max{32};
    property<unit> blur_multiplier{0};
    property<bool> shadow_enabled{false};
    property<color> shadow_color{black};
    property<unit> shadow_opacity{1};
    property<unit> shadow_blur{1};
    property<unit> shadow_horizontal_offset{0};
    property<unit> shadow_vertical_offset{0};
    property<unit> shadow_scale{1};
    property<unit> brightness{0};
    property<unit> contrast{0};
    property<unit> saturation{0};
    property<unit> colorization{0};
    property<color> colorization_color{red};
    property<bool> mask_enabled{false};
    property<item_ptr> mask_source;
    property<unit> mask_threshold_min{0};
    property<unit> mask_threshold_max{1};
    property<unit> mask_spread_at_min{0};
    property<unit> mask_spread_at_max{0};
    property<bool> mask_inverted{false};

    const read_only_property<bool> has_proxy_source{has_proxy_source_};
    const read_only_property<rect> item_rect{item_rect_};

    multi_effect();
    ~multi_effect() override;

protected:
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    friend class item_layer;
    rect effect_rect(size target) const;
    void render_effect(gfx::context ctx, const gfx::texture& input,
                       size source_size, size target);
    std::unique_ptr<multi_effect_impl> impl_;
};
} // namespace circle
