#include "private/source_layer.hpp"
#include <circle/item.hpp>
#include <circle/item_layer.hpp>
#include <circle/multi_effect.hpp>

namespace circle {
struct item_layer_impl
{
    item& owner;
    detail::source_layer source;
    tracking_ptr<multi_effect> effect;
    scoped_connection effect_changed;
    scoped_connection effect_destroyed;
    explicit item_layer_impl(item& owner) : owner(owner) {}
};

item_layer::item_layer(item& owner)
    : impl_(std::make_unique<item_layer_impl>(owner))
{
    effect.value_changed() += [this] {
        impl_->effect_changed.disconnect();
        impl_->effect_destroyed.disconnect();
        impl_->effect = *effect;
        if (impl_->effect)
        {
            impl_->effect_changed = impl_->effect->visual_changed.connect(
                [this] { impl_->owner.redraw_presentation(); });
            impl_->effect_destroyed = impl_->effect.before_destroyed().connect(
                [this] { impl_->owner.redraw_presentation(); });
        }
        impl_->owner.redraw_presentation();
    };
    auto changed = [this] {
        impl_->source.schedule_update();
        impl_->owner.redraw_presentation();
    };
    enabled.value_changed() += [this, changed] {
        if (!enabled)
        {
            impl_->source.clear();
        }
        changed();
    };
    live.value_changed() += changed;
    source_rect.value_changed() += changed;
    texture_size.value_changed() += changed;
    smooth.value_changed() += [&owner] { owner.redraw_presentation(); };
}

item_layer::~item_layer() = default;

void item_layer::schedule_update()
{
    impl_->source.schedule_update();
    impl_->owner.redraw_presentation();
}

gfx::texture item_layer::texture(gfx::context ctx)
{
    return impl_->source.get(impl_->owner, ctx, *source_rect, *texture_size,
                             *live);
}

void item_layer::render(gfx::context ctx)
{
    const size target{*impl_->owner.width, *impl_->owner.height};
    if (impl_->effect)
    {
        const rect area = impl_->effect->effect_rect(target);
        const bool padded = !(area == rect{0, 0, target.width, target.height});
        const float ratio = ctx.device_pixel_ratio;
        source_rect = padded ? detail::pixel_aligned(area, ratio) : rect{};
        const auto image =
            padded ? texture(ctx)
                   : detail::cover_item(texture(ctx), target, ratio);
        impl_->effect->set_has_proxy_source(false);
        impl_->effect->render_effect(ctx, image, target, target);
    }
    else
    {
        const auto image = texture(ctx);
        // The capture is rounded up to whole pixels. Like Qt, present it at
        // that size: squeezing it into fractional bounds drops pixels.
        rect destination = image.bounds;
        if (texture_size->width <= 0)
        {
            destination.width = image.width() / ctx.device_pixel_ratio;
        }
        if (texture_size->height <= 0)
        {
            destination.height = image.height() / ctx.device_pixel_ratio;
        }
        detail::draw_texture(ctx, image, destination, *smooth);
    }
}
} // namespace circle
