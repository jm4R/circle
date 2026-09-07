#include "effect_source_proxy.hpp"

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
    const bool padded = !(area == rect{}) && !(area == base);
    if (source_->layer.enabled)
    {
        // Like Qt, padding configures the existing layer, avoiding a second
        // capture.
        source_->layer.source_rect = area;
        source_->layer.smooth = true;
        proxy_.reset();
        return source_->texture(ctx);
    }
    if (!padded && source_->children().empty() &&
        source_->is_texture_provider())
    {
        proxy_.reset();
        auto result = source_->texture(ctx);
        result.bounds = {0, 0, *source_->width, *source_->height};
        return result;
    }
    if (!proxy_)
    {
        proxy_ = std::make_unique<shader_effect_source>();
        proxy_->source_item = source_;
    }
    proxy_->source_rect = area;
    return proxy_->texture(ctx);
}
} // namespace circle::detail
