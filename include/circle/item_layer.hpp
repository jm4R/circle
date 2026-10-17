#pragma once

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/texture.hpp>
#include <circle/utils/gfx.hpp>
#include <memory>

namespace circle {

class item;
class multi_effect;
struct item_layer_impl;

class CIRCLE_API item_layer
{
public:
    property<bool> enabled{false};
    property<bool> live{true};
    property<bool> smooth{false};
    property<rect> source_rect;
    property<size> texture_size;
    property<tracking_ptr<multi_effect>> effect;

    explicit item_layer(item& owner);
    ~item_layer();
    void schedule_update();

private:
    friend class item;
    gfx::texture texture(gfx::context ctx);
    void render(gfx::context ctx);
    std::unique_ptr<item_layer_impl> impl_;
};

} // namespace circle
