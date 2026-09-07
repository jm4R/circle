#include "private/source_layer.hpp"
#include <circle/item.hpp>
#include <circle/item_layer.hpp>

namespace circle {
struct item_layer_impl
{
    item& owner;
    detail::source_layer source;
    explicit item_layer_impl(item& owner) : owner(owner) {}
};

item_layer::item_layer(item& owner)
    : impl_(std::make_unique<item_layer_impl>(owner))
{
    auto changed = [this] {
        impl_->source.schedule_update();
        impl_->owner.redraw();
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
    smooth.value_changed() += [&owner] { owner.redraw(); };
}

item_layer::~item_layer() = default;

void item_layer::schedule_update()
{
    impl_->source.schedule_update();
    impl_->owner.redraw();
}

gfx::texture item_layer::texture(gfx::context ctx)
{
    return impl_->source.get(impl_->owner, ctx, *source_rect, *texture_size,
                             *live);
}

void item_layer::render(gfx::context ctx)
{
    const auto image = texture(ctx);
    detail::draw_texture(ctx, image, image.bounds, *smooth);
}
} // namespace circle
