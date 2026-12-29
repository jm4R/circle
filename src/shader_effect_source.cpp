#include "private/source_layer.hpp"
#include <circle/scene.hpp>
#include <circle/shader_effect_source.hpp>
#include <circle/timer.hpp>
#include <cmath>

namespace circle {
struct shader_effect_source_impl
{
    detail::source_layer capture;
    item_ptr observed;
    item_ptr hidden;
    scoped_connection changed;
    scoped_connection destroyed;
    bool scheduled{true};
    unsigned capture_depth{};
    std::unique_ptr<timer> feedback;
};

shader_effect_source::shader_effect_source()
    : impl_(std::make_unique<shader_effect_source_impl>())
{
    source_item.value_changed() += [this] { update_source(); };
    hide_source.value_changed() += [this] { update_hidden_source(); };
    auto configuration_changed = [this] {
        update_feedback();
        redraw();
    };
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
            impl_->feedback.reset();
            redraw();
        });
    }
    update_hidden_source();
    update_feedback();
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

void shader_effect_source::update_feedback()
{
    auto* owner_scene = scene();
    if (!recursive || !live || !impl_->observed || !owner_scene)
    {
        impl_->feedback.reset();
        return;
    }
    if (!impl_->feedback)
    {
        impl_->feedback =
            std::make_unique<timer>(owner_scene->runtime_service());
        impl_->feedback->interval = 16u;
        impl_->feedback->repeat = true;
        impl_->feedback->triggered += [this] { schedule_update(); };
        impl_->feedback->start();
    }
}

void shader_effect_source::schedule_update()
{
    impl_->capture.schedule_update();
    impl_->scheduled = true;
    redraw();
}

gfx::texture shader_effect_source::texture(gfx::context ctx)
{
    return layer.enabled ? item::texture(ctx) : capture_texture(ctx);
}

gfx::texture shader_effect_source::capture_texture(gfx::context ctx)
{
    if (!*source_item)
    {
        return {};
    }
    update_feedback();
    struct guard
    {
        unsigned& depth;
        explicit guard(unsigned& depth) : depth(depth) { ++depth; }
        ~guard() { --depth; }
    } capture_guard(impl_->capture_depth);
    auto result = impl_->capture.get(*impl_->observed, ctx, *source_rect,
                                     *texture_size, *live, *recursive, true);
    if (result && impl_->capture_depth == 1 &&
        std::exchange(impl_->scheduled, false))
    {
        scheduled_update_completed();
    }
    return result;
}

void shader_effect_source::draw(gfx::context ctx)
{
    const auto image = capture_texture(ctx);
    // The capture is rounded up to whole pixels, so like Qt round up the target
    // as well: squeezing it into fractional bounds drops pixels.
    const float ratio = ctx.device_pixel_ratio;
    const rect destination{0, 0, std::ceil(*width * ratio) / ratio,
                           std::ceil(*height * ratio) / ratio};
    detail::draw_texture(ctx, image, destination, *smooth);
}
} // namespace circle
