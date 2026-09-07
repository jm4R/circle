#include "private/source_layer.hpp"
#include <circle/shader_effect_source.hpp>

namespace circle {
struct shader_effect_source_impl
{
    detail::source_layer capture;
    item_ptr observed;
    item_ptr hidden;
    scoped_connection changed;
    scoped_connection destroyed;
    bool scheduled{};
};

shader_effect_source::shader_effect_source()
    : impl_(std::make_unique<shader_effect_source_impl>())
{
    source_item.value_changed() += [this] { update_source(); };
    hide_source.value_changed() += [this] { update_hidden_source(); };
    auto configuration_changed = [this] { schedule_update(); };
    source_rect.value_changed() += configuration_changed;
    texture_size.value_changed() += configuration_changed;
    recursive.value_changed() += configuration_changed;
    live.value_changed() += configuration_changed;
    redraw_on(smooth);
}

shader_effect_source::~shader_effect_source()
{
    impl_->changed.disconnect();
    impl_->destroyed.disconnect();
    if (impl_->hidden)
    {
        impl_->hidden->deref_hidden_source();
    }
}

void shader_effect_source::update_source()
{
    impl_->changed.disconnect();
    impl_->destroyed.disconnect();
    impl_->observed = *source_item;
    impl_->capture.clear();
    if (impl_->observed)
    {
        impl_->changed = impl_->observed->visual_changed.connect([this] {
            if (live)
            {
                redraw();
            }
        });
        impl_->destroyed = impl_->observed.before_destroyed().connect([this] {
            impl_->capture.clear();
            redraw();
        });
    }
    update_hidden_source();
    redraw();
}

void shader_effect_source::update_hidden_source()
{
    item_ptr next = hide_source ? *source_item : item_ptr{};
    if (next == impl_->hidden)
    {
        return;
    }
    if (impl_->hidden)
    {
        impl_->hidden->deref_hidden_source();
    }
    impl_->hidden = next;
    if (impl_->hidden)
    {
        impl_->hidden->ref_hidden_source();
    }
    redraw();
}

void shader_effect_source::schedule_update()
{
    impl_->capture.schedule_update();
    impl_->scheduled = true;
    redraw();
}

gfx::texture shader_effect_source::texture(gfx::context ctx)
{
    if (layer.enabled)
    {
        return item::texture(ctx);
    }
    if (!*source_item)
    {
        return {};
    }
    auto result = impl_->capture.get(*impl_->observed, ctx, *source_rect,
                                     *texture_size, *live, *recursive);
    if (result && std::exchange(impl_->scheduled, false))
    {
        scheduled_update_completed();
    }
    return result;
}

void shader_effect_source::draw(gfx::context ctx)
{
    // Bypass this item's own layer when capturing it.
    if (!*source_item)
    {
        return;
    }
    auto result = impl_->capture.get(*impl_->observed, ctx, *source_rect,
                                     *texture_size, *live, *recursive);
    detail::draw_texture(ctx, result, {0, 0, *width, *height}, *smooth);
    if (result && std::exchange(impl_->scheduled, false))
    {
        scheduled_update_completed();
    }
}
} // namespace circle
