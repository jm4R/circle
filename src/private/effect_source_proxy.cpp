#include "effect_source_proxy.hpp"
#include "source_layer.hpp"

namespace circle::detail {
void effect_source_proxy::set_source(item_ptr source,
                                     std::function<void()> changed)
{
    if (source == source_)
    {
        return;
    }
    changed_.disconnect();
    destroyed_.disconnect();
    source_ = source;
    proxy_.reset();
    if (source_)
    {
        changed_ = source_->visual_changed.connect(changed);
        destroyed_ = source_.before_destroyed().connect(std::move(changed));
    }
}

gfx::texture effect_source_proxy::get(gfx::context ctx, rect area)
{
    if (!source_)
    {
        proxy_.reset();
        return {};
    }
    source_->ensure_polished();
    const rect base{0, 0, *source_->width, *source_->height};
    const size item_size{base.width, base.height};
    const bool padded = !(area == rect{}) && !(area == base);
    if (source_->layer.enabled)
    {
        // Like Qt, padding configures the existing layer, avoiding a second
        // capture.
        source_->layer.source_rect = padded ? area : rect{};
        source_->layer.smooth = true;
        proxy_.reset();
        auto result = source_->texture(ctx);
        return padded ? result
                      : cover_item(std::move(result), item_size,
                                   ctx.device_pixel_ratio);
    }
    if (!padded && source_->children().empty() &&
        source_->is_texture_provider())
    {
        proxy_.reset();
        return cover_item(source_->texture(ctx), item_size,
                          ctx.device_pixel_ratio);
    }
    if (!proxy_)
    {
        proxy_ = std::make_unique<shader_effect_source>();
        proxy_->source_item = source_;
    }
    proxy_->source_rect =
        padded ? area : pixel_aligned(base, ctx.device_pixel_ratio);
    return proxy_->texture(ctx);
}
} // namespace circle::detail
