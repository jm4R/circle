#include <circle/opengl.hpp>

#include "private/render_device.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <stdexcept>
#include <thread>
#include <utility>

namespace circle {
namespace {

std::atomic<std::uint64_t> next_external_identity{1};

void validate(const external_opengl_framebuffer& framebuffer)
{
    if (framebuffer.pixel_width == 0 || framebuffer.pixel_height == 0 ||
        framebuffer.pixel_width > 16384 || framebuffer.pixel_height > 16384 ||
        std::uint64_t{framebuffer.pixel_width} * framebuffer.pixel_height >
            16777216)
        throw std::invalid_argument(
            "external_opengl_target: unsupported framebuffer size");
    if (!std::isfinite(framebuffer.device_pixel_ratio) ||
        framebuffer.device_pixel_ratio <= 0.0f)
        throw std::invalid_argument(
            "external_opengl_target: DPR must be finite and positive");
    if (framebuffer.sample_count > 64 || framebuffer.stencil_bits > 32)
        throw std::invalid_argument(
            "external_opengl_target: invalid sample or stencil metadata");
    if (framebuffer.format != external_opengl_format::rgba8)
        throw std::invalid_argument(
            "external_opengl_target: only RGBA8 is supported");
}

} // namespace

struct external_opengl_device::impl
{
    external_opengl_context_descriptor descriptor;
    std::shared_ptr<gfx::render_device> device;
    std::thread::id owner_thread{std::this_thread::get_id()};
    std::uint64_t identity{};
    std::string renderer_name;
    bool owns_device{true};

    void require_owner_thread() const
    {
        if (std::this_thread::get_id() != owner_thread)
            throw std::logic_error(
                "external_opengl_device: operation on the wrong thread");
    }
};

external_opengl_device::external_opengl_device(
    external_opengl_context_descriptor descriptor)
    : impl_{std::make_shared<impl>()}
{
    impl_->descriptor = descriptor;
    impl_->identity = descriptor.identity
                          ? descriptor.identity
                          : next_external_identity.fetch_add(1);
    impl_->device = gfx::render_device::adopt(descriptor);
    impl_->renderer_name = impl_->device->name();
}

external_opengl_device::external_opengl_device(
    external_opengl_context_descriptor descriptor,
    std::shared_ptr<gfx::render_device> device)
    : impl_{std::make_shared<impl>()}
{
    impl_->descriptor = descriptor;
    impl_->identity = descriptor.identity
                          ? descriptor.identity
                          : next_external_identity.fetch_add(1);
    impl_->device = std::move(device);
    impl_->owns_device = false;
    impl_->renderer_name = impl_->device->name();
}

external_opengl_device::~external_opengl_device()
{
    release();
}
external_opengl_device::external_opengl_device(
    external_opengl_device&&) noexcept = default;
external_opengl_device&
external_opengl_device::operator=(external_opengl_device&& other) noexcept
{
    if (this != &other)
    {
        release();
        impl_ = std::move(other.impl_);
    }
    return *this;
}

void external_opengl_device::release() noexcept
{
    if (!impl_ || !impl_->device)
    {
        return;
    }
    if (std::this_thread::get_id() != impl_->owner_thread)
    {
        // Ganesh is single-owner: releasing or abandoning it here is invalid
        // and a silent leak would hide the lifetime bug.
        std::fputs("circle: external_opengl_device destroyed outside its "
                   "owner thread\n",
                   stderr);
        std::terminate();
    }
    if (impl_->owns_device)
        impl_->device->shutdown();
}

bool external_opengl_device::valid() const
{
    if (!impl_)
        return false;
    impl_->require_owner_thread();
    return impl_->device && impl_->device->valid();
}

void external_opengl_device::invalidate()
{
    if (!impl_)
        return;
    impl_->require_owner_thread();
    if (impl_->device)
        impl_->device->shutdown();
}

std::uint64_t external_opengl_device::identity() const
{
    return impl_ ? impl_->identity : 0;
}

const std::string& external_opengl_device::renderer_name() const
{
    static const std::string empty;
    return impl_ ? impl_->renderer_name : empty;
}

struct external_opengl_target::impl
{
    std::shared_ptr<external_opengl_device::impl> external;
    external_opengl_framebuffer framebuffer;
    sk_sp<SkSurface> surface;
    bool active{};
    bool state_saved{};

    void require_owner_thread() const
    {
        external->require_owner_thread();
    }

    void finish_external_access(bool restore_saved_state) noexcept
    {
        try
        {
            if (external->device && external->device->valid())
                external->device->reset_state();
        }
        catch (...)
        {
        }
        try
        {
            if (restore_saved_state && external->descriptor.restore_state)
                external->descriptor.restore_state(
                    external->descriptor.user_data);
        }
        catch (...)
        {
        }
        try
        {
            if (external->descriptor.clear_current)
                external->descriptor.clear_current(
                    external->descriptor.user_data);
        }
        catch (...)
        {
        }
    }

    void restore() noexcept
    {
        if (!active)
            return;
        active = false;
        finish_external_access(state_saved);
        state_saved = false;
    }

    void release_surface() noexcept
    {
        if (!surface)
            return;
        bool current{};
        try
        {
            current = external && external->device &&
                      external->device->valid() &&
                      external->device->activate();
        }
        catch (...)
        {
        }
        surface.reset();
        if (current && external->descriptor.clear_current)
        {
            try
            {
                external->descriptor.clear_current(
                    external->descriptor.user_data);
            }
            catch (...)
            {
            }
        }
    }

    ~impl()
    {
        restore();
        release_surface();
    }
};

external_opengl_target::external_opengl_target(
    external_opengl_device& device,
    external_opengl_framebuffer framebuffer)
    : impl_{std::make_unique<impl>()}
{
    if (!device.impl_)
        throw std::invalid_argument(
            "external_opengl_target: device was moved from");
    validate(framebuffer);
    impl_->external = device.impl_;
    impl_->framebuffer = framebuffer;
}

external_opengl_target::~external_opengl_target() = default;

void external_opengl_target::set_framebuffer(
    external_opengl_framebuffer framebuffer)
{
    impl_->require_owner_thread();
    if (impl_->active)
        throw std::logic_error(
            "external_opengl_target: cannot replace an active framebuffer");
    validate(framebuffer);
    impl_->release_surface();
    impl_->framebuffer = framebuffer;
}

external_opengl_framebuffer external_opengl_target::framebuffer() const
{
    return impl_->framebuffer;
}

bool external_opengl_target::available() const
{
    impl_->require_owner_thread();
    return impl_->external->device && impl_->external->device->valid();
}

bool external_opengl_target::begin_frame(gfx::context& ctx)
{
    impl_->require_owner_thread();
    if (impl_->active)
        throw std::logic_error(
            "external_opengl_target: frame is already active");
    if (!available() || !impl_->external->device->activate())
        return false;

    impl_->active = true;
    try
    {
        if (impl_->external->descriptor.save_state)
        {
            impl_->external->descriptor.save_state(
                impl_->external->descriptor.user_data);
            impl_->state_saved = true;
        }
        impl_->external->device->reset_state();
        const auto& framebuffer = impl_->framebuffer;
        impl_->surface = impl_->external->device->framebuffer(
            framebuffer.framebuffer,
            static_cast<int>(framebuffer.pixel_width),
            static_cast<int>(framebuffer.pixel_height),
            static_cast<int>(framebuffer.sample_count),
            static_cast<int>(framebuffer.stencil_bits), framebuffer.origin);
        if (!impl_->surface)
        {
            impl_->restore();
            return false;
        }

        ctx.device = impl_->external->device;
        ctx.surface = impl_->surface.get();
        ctx.canvas = impl_->surface->getCanvas();
        ctx.device_pixel_ratio = framebuffer.device_pixel_ratio;
        ctx.canvas->restoreToCount(1);
        ctx.canvas->resetMatrix();
        ctx.canvas->scale(framebuffer.device_pixel_ratio,
                          framebuffer.device_pixel_ratio);
        return true;
    }
    catch (...)
    {
        impl_->restore();
        throw;
    }
}

void external_opengl_target::end_frame(gfx::context&)
{
    impl_->require_owner_thread();
    if (!impl_->active)
        throw std::logic_error(
            "external_opengl_target: no active frame");
    try
    {
        impl_->external->device->submit();
        impl_->restore();
    }
    catch (...)
    {
        impl_->restore();
        throw;
    }
}

void external_opengl_target::abort_frame(gfx::context&) noexcept
{
    impl_->restore();
}

gfx::pixel_buffer external_opengl_target::read_pixels() const
{
    impl_->require_owner_thread();
    if (impl_->active)
        throw std::logic_error(
            "external_opengl_target: cannot read an active frame");
    gfx::pixel_buffer result;
    if (!impl_->surface || !available() ||
        !impl_->external->device->activate())
        return result;

    const auto& framebuffer = impl_->framebuffer;
    result.width = framebuffer.pixel_width;
    result.height = framebuffer.pixel_height;
    result.row_bytes = std::size_t{result.width} * 4;
    if (result.height >
        std::numeric_limits<std::size_t>::max() / result.row_bytes)
        return {};
    result.data.resize(result.row_bytes * result.height);
    const auto info =
        SkImageInfo::Make(result.width, result.height, kRGBA_8888_SkColorType,
                          kPremul_SkAlphaType);

    bool state_saved{};
    bool succeeded{};
    try
    {
        if (impl_->external->descriptor.save_state)
        {
            impl_->external->descriptor.save_state(
                impl_->external->descriptor.user_data);
            state_saved = true;
        }
        impl_->external->device->reset_state();
        succeeded = impl_->surface->readPixels(
            info, result.data.data(), result.row_bytes, 0, 0);
        impl_->external->device->submit(true);
    }
    catch (...)
    {
        impl_->finish_external_access(state_saved);
        throw;
    }
    impl_->finish_external_access(state_saved);
    return succeeded ? result : gfx::pixel_buffer{};
}

} // namespace circle
