#include <circle/embedded_view.hpp>

#include <circle/render_target.hpp>

#include <cmath>
#include <stdexcept>

namespace circle {

struct embedded_view::impl
{
    explicit impl(embedded_view_options value) : options{value}, view{owner, 0, 0}
    {
    }

    embedded_view_options options;
    runtime owner;
    scene view;
    std::unique_ptr<render_target> target;
    float device_pixel_ratio{1};
};

embedded_view::embedded_view(embedded_view_options options)
    : impl_{std::make_unique<impl>(options)}
{
}

embedded_view::~embedded_view()
{
    runtime_activation activation{impl_->owner};
    impl_.reset();
}

void embedded_view::set_size(int logical_width, int logical_height,
                             float device_pixel_ratio)
{
    if (logical_width < 0 || logical_height < 0 ||
        !std::isfinite(device_pixel_ratio) || device_pixel_ratio <= 0)
        throw std::invalid_argument("embedded_view: invalid size or DPR");
    runtime_activation activation{impl_->owner};
    impl_->view.width = static_cast<unit>(logical_width);
    impl_->view.height = static_cast<unit>(logical_height);
    impl_->device_pixel_ratio = device_pixel_ratio;
}

void embedded_view::update(std::chrono::nanoseconds elapsed)
{
    impl_->owner.advance(elapsed);
}

render_result embedded_view::render(render_options options)
{
    runtime_activation activation{impl_->owner};
    if (!impl_->target)
        return render_result::target_unavailable;
    return impl_->view.render(*impl_->target, options);
}

bool embedded_view::handle_event(pointer_event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_pointer_event(value);
    return value.accepted;
}

bool embedded_view::handle_event(wheel_event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_wheel_event(value);
    return value.accepted;
}

bool embedded_view::handle_event(key_event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_key_event(value);
    return value.accepted;
}

bool embedded_view::handle_event(text_input_event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_text_input_event(value);
    return value.accepted;
}

bool embedded_view::handle_event(input_method_event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_input_method_event(value);
    return value.accepted;
}

bool embedded_view::handle_event(event& value)
{
    runtime_activation activation{impl_->owner};
    impl_->view.send_event(value);
    switch (value.type)
    {
    case event_type::pointer:
        return value.pointer.accepted;
    case event_type::wheel:
        return value.wheel.accepted;
    case event_type::key:
        return value.key.accepted;
    case event_type::text_input:
        return value.text_input.accepted;
    case event_type::input_method:
        return value.input_method.accepted;
    default:
        return false;
    }
}

void embedded_view::cancel_pointer_sequence()
{
    runtime_activation activation{impl_->owner};
    impl_->view.cancel_pointer_sequence();
}

bool embedded_view::update_pending() const
{
    return impl_->view.update_pending();
}

item& embedded_view::content_item()
{
    return *impl_->view.content_item;
}

item& embedded_view::overlay()
{
    return *impl_->view.overlay;
}

property<circle::theme>& embedded_view::theme()
{
    return impl_->view.theme;
}

runtime& embedded_view::runtime_service()
{
    return impl_->owner;
}

void embedded_view::set_raster_target_for_test(unsigned width, unsigned height,
                                               float device_pixel_ratio)
{
    runtime_activation activation{impl_->owner};
    impl_->target =
        std::make_unique<raster_target>(width, height, device_pixel_ratio);
}

} // namespace circle
