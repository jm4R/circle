#include <circle/embedded_view.hpp>

#include "private/current_opengl.hpp"
#include <circle/render_target.hpp>

#include <cmath>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace circle {
#if defined(__GNUC__)
#    define CIRCLE_PRIVATE_IMPL __attribute__((visibility("hidden")))
#else
#    define CIRCLE_PRIVATE_IMPL
#endif
class embedded_scene final : public scene
{
public:
    embedded_scene(runtime& owner, embedded_platform_services& services)
        : scene{owner, 0, 0}, services_{services}
    {
    }

    void start_text_input(input_method_hints) override
    {
        if (services_.set_text_input_active)
        {
            services_.set_text_input_active(true);
        }
    }
    void stop_text_input() override
    {
        if (services_.set_text_input_active)
        {
            services_.set_text_input_active(false);
        }
    }
    void set_text_input_area(rect area) override
    {
        if (services_.set_input_method_area)
        {
            services_.set_input_method_area(area);
        }
    }
    void set_input_method_state(const input_method_state& state) override
    {
        if (services_.set_input_method_state)
        {
            services_.set_input_method_state(state);
        }
    }
    void set_cursor(cursor_shape shape) override
    {
        if (services_.set_cursor)
        {
            services_.set_cursor(shape);
        }
    }
    bool show_file_dialog(file_dialog_request request) override
    {
        if (!services_.show_file_dialog)
        {
            return false;
        }
        services_.show_file_dialog(std::move(request));
        return true;
    }

    std::string clipboard_text() const override
    {
        return services_.read_clipboard ? services_.read_clipboard()
                                        : std::string{};
    }
    void set_clipboard_text(const std::string& value) override
    {
        if (services_.write_clipboard)
        {
            services_.write_clipboard(value);
        }
    }

private:
    embedded_platform_services& services_;
};

struct CIRCLE_PRIVATE_IMPL embedded_view::impl
{
    explicit impl(embedded_view_options value)
        : options{value}, view{owner, services}
    {
    }

    embedded_view_options options;
    embedded_platform_services services;
    runtime owner;
    embedded_scene view;
    // The target uses the session until it is destroyed.
    std::unique_ptr<detail::current_opengl_session> opengl;
    std::unique_ptr<render_target> target;
    float device_pixel_ratio{1};
    std::mutex posted_mutex;
    std::deque<event> posted_events;
    bool accepting_posted_events{true};
};

#undef CIRCLE_PRIVATE_IMPL

embedded_view::embedded_view(embedded_view_options options)
    : impl_{std::make_unique<impl>(options)}
{
}

embedded_view::~embedded_view()
{
    {
        std::lock_guard<std::mutex> lock{impl_->posted_mutex};
        impl_->accepting_posted_events = false;
        impl_->posted_events.clear();
    }
    impl_->services = {};
    std::optional<runtime_activation> activation;
    if (runtime::current() != &impl_->owner)
    {
        activation.emplace(impl_->owner);
    }
    impl_.reset();
}

void embedded_view::initialize_opengl(void* context_identity)
{
    runtime_activation activation{impl_->owner};
    impl_->target.reset();
    impl_->opengl = std::make_unique<detail::current_opengl_session>(
        context_identity,
        impl_->options.gl_state == embedded_gl_state_policy::preserve
            ? detail::current_gl_state_policy::preserve
            : detail::current_gl_state_policy::host_resets);
}

void embedded_view::set_size(int logical_width, int logical_height,
                             float device_pixel_ratio)
{
    if (logical_width < 0 || logical_height < 0 ||
        !std::isfinite(device_pixel_ratio) || device_pixel_ratio <= 0)
    {
        throw std::invalid_argument("embedded_view: invalid size or DPR");
    }
    runtime_activation activation{impl_->owner};
    impl_->view.width = static_cast<unit>(logical_width);
    impl_->view.height = static_cast<unit>(logical_height);
    impl_->device_pixel_ratio = device_pixel_ratio;
}

void embedded_view::update(std::chrono::nanoseconds elapsed)
{
    std::deque<event> posted;
    {
        std::lock_guard<std::mutex> lock{impl_->posted_mutex};
        posted.swap(impl_->posted_events);
    }
    runtime_activation activation{impl_->owner};
    for (auto& value : posted)
    {
        impl_->view.send_event(value);
    }
    impl_->owner.advance(elapsed);
}

render_result embedded_view::render(render_options options)
{
    runtime_activation activation{impl_->owner};
    if (impl_->opengl)
    {
        const auto framebuffer = impl_->opengl->framebuffer(
            static_cast<int>(*impl_->view.width),
            static_cast<int>(*impl_->view.height), impl_->device_pixel_ratio);
        if (auto* target =
                dynamic_cast<external_opengl_target*>(impl_->target.get()))
        {
            const auto current = target->framebuffer();
            if (current.framebuffer != framebuffer.framebuffer ||
                current.pixel_width != framebuffer.pixel_width ||
                current.pixel_height != framebuffer.pixel_height ||
                current.device_pixel_ratio != framebuffer.device_pixel_ratio ||
                current.sample_count != framebuffer.sample_count ||
                current.stencil_bits != framebuffer.stencil_bits ||
                current.format != framebuffer.format ||
                current.origin != framebuffer.origin)
            {
                target->set_framebuffer(framebuffer);
            }
        }
        else
        {
            impl_->target = std::make_unique<external_opengl_target>(
                impl_->opengl->device(), framebuffer);
        }
    }
    if (!impl_->target)
    {
        return render_result::target_unavailable;
    }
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

void embedded_view::set_input_panel_state(bool visible, rect area)
{
    runtime_activation activation{impl_->owner};
    impl_->view.set_input_panel_state(visible, area);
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

bool embedded_view::post_event(event value)
{
    switch (value.type)
    {
    case event_type::pointer:
    case event_type::wheel:
    case event_type::key:
    case event_type::text_input:
    case event_type::input_method:
        break;
    default:
        return false;
    }
    std::lock_guard<std::mutex> lock{impl_->posted_mutex};
    if (!impl_->accepting_posted_events ||
        impl_->posted_events.size() >= impl_->options.posted_event_capacity)
    {
        return false;
    }
    impl_->posted_events.push_back(std::move(value));
    return true;
}

void embedded_view::set_platform_services(embedded_platform_services services)
{
    impl_->owner.require_owner_thread();
    impl_->services = std::move(services);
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
    return *impl_->view.content_item();
}

item& embedded_view::overlay()
{
    return *impl_->view.overlay();
}

property<circle::theme>& embedded_view::theme()
{
    return impl_->view.theme;
}

void embedded_view::abandon_context() noexcept
{
    if (!impl_)
    {
        return;
    }
    impl_->target.reset();
    if (impl_->opengl)
    {
        impl_->opengl->abandon();
    }
    impl_->opengl.reset();
}

runtime& embedded_view::runtime_service()
{
    return impl_->owner;
}

const void* embedded_view::opengl_device_identity_for_test() const
{
    return impl_->opengl ? impl_->opengl->shared_device_identity() : nullptr;
}

unsigned embedded_view::opengl_preservation_queries_for_test() const
{
    return impl_->opengl ? impl_->opengl->preservation_query_count() : 0;
}

void embedded_view::set_raster_target_for_test(unsigned width, unsigned height,
                                               float device_pixel_ratio)
{
    runtime_activation activation{impl_->owner};
    impl_->target =
        std::make_unique<raster_target>(width, height, device_pixel_ratio);
}

} // namespace circle
