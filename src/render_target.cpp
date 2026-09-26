#include <circle/render_target.hpp>

#include "private/render_device.hpp"
#include "private/texture_backend.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

namespace circle {

namespace {

constexpr int max_pixel_side = 16384;
constexpr std::uint64_t max_pixel_count = 16777216;

float checked_ratio(float device_pixel_ratio)
{
    if (!std::isfinite(device_pixel_ratio) || device_pixel_ratio <= 0.0f)
    {
        throw std::invalid_argument(
            "render target: device pixel ratio must be finite and positive");
    }
    return device_pixel_ratio;
}

void check_pixel_size(std::uint64_t pixel_width, std::uint64_t pixel_height)
{
    if (pixel_width == 0 || pixel_height == 0 || pixel_width > max_pixel_side ||
        pixel_height > max_pixel_side ||
        pixel_width * pixel_height > max_pixel_count)
    {
        throw std::invalid_argument("render target: unsupported size " +
                                    std::to_string(pixel_width) + "x" +
                                    std::to_string(pixel_height));
    }
}

SkISize pixel_size(unsigned width, unsigned height, float device_pixel_ratio)
{
    const auto pixel_width =
        static_cast<std::uint64_t>(std::ceil(width * device_pixel_ratio));
    const auto pixel_height =
        static_cast<std::uint64_t>(std::ceil(height * device_pixel_ratio));
    check_pixel_size(pixel_width, pixel_height);
    return SkISize::Make(static_cast<int>(pixel_width),
                         static_cast<int>(pixel_height));
}

SkImageInfo pixel_info(int pixel_width, int pixel_height)
{
    return SkImageInfo::Make(pixel_width, pixel_height, kRGBA_8888_SkColorType,
                             kPremul_SkAlphaType);
}

void prepare_canvas(gfx::context& ctx, SkSurface& surface,
                    float device_pixel_ratio)
{
    ctx.surface = &surface;
    ctx.canvas = surface.getCanvas();
    ctx.device_pixel_ratio = device_pixel_ratio;
    ctx.canvas->restoreToCount(1);
    ctx.canvas->resetMatrix();
    ctx.canvas->scale(device_pixel_ratio, device_pixel_ratio);
}

rect logical_bounds(unit width, unit height)
{
    return rect{0, 0, width, height};
}

} // namespace

render_target::~render_target() = default;

struct raster_target::impl
{
    sk_sp<SkSurface> surface;
    float device_pixel_ratio{1.0f};
    unit logical_width{};
    unit logical_height{};
    bool borrowed{};
};

raster_target::raster_target(unsigned width, unsigned height,
                             float device_pixel_ratio)
    : impl_{std::make_unique<impl>()}
{
    resize(width, height, device_pixel_ratio);
}

raster_target::raster_target(void* pixels, std::uint32_t pixel_width,
                             std::uint32_t pixel_height, std::size_t row_bytes,
                             float device_pixel_ratio)
    : impl_{std::make_unique<impl>()}
{
    impl_->device_pixel_ratio = checked_ratio(device_pixel_ratio);
    impl_->logical_width =
        static_cast<unit>(pixel_width) / impl_->device_pixel_ratio;
    impl_->logical_height =
        static_cast<unit>(pixel_height) / impl_->device_pixel_ratio;
    impl_->borrowed = true;
    check_pixel_size(pixel_width, pixel_height);
    if (!pixels || row_bytes < std::size_t{pixel_width} * 4 ||
        row_bytes % 4 != 0)
    {
        throw std::invalid_argument(
            "raster_target: invalid pixel memory or row bytes");
    }
    impl_->surface =
        SkSurfaces::WrapPixels(pixel_info(static_cast<int>(pixel_width),
                                          static_cast<int>(pixel_height)),
                               pixels, row_bytes);
    if (!impl_->surface)
    {
        throw std::invalid_argument("raster_target: cannot wrap pixel memory");
    }
}

raster_target::~raster_target() = default;

void raster_target::resize(unsigned width, unsigned height,
                           float device_pixel_ratio)
{
    if (impl_->borrowed)
    {
        throw std::logic_error("raster_target: cannot resize borrowed memory");
    }
    const float ratio = checked_ratio(device_pixel_ratio);
    const auto size = pixel_size(width, height, ratio);
    auto surface = SkSurfaces::Raster(pixel_info(size.width(), size.height()));
    if (!surface)
    {
        throw std::runtime_error("raster_target: cannot allocate pixels");
    }
    impl_->surface = std::move(surface);
    impl_->device_pixel_ratio = ratio;
    impl_->logical_width = static_cast<unit>(width);
    impl_->logical_height = static_cast<unit>(height);
}

std::uint32_t raster_target::pixel_width() const
{
    return static_cast<std::uint32_t>(impl_->surface->width());
}

std::uint32_t raster_target::pixel_height() const
{
    return static_cast<std::uint32_t>(impl_->surface->height());
}

std::size_t raster_target::row_bytes() const
{
    SkPixmap pixmap;
    return impl_->surface->peekPixels(&pixmap) ? pixmap.rowBytes() : 0;
}

float raster_target::device_pixel_ratio() const
{
    return impl_->device_pixel_ratio;
}

const void* raster_target::pixels() const
{
    SkPixmap pixmap;
    return impl_->surface->peekPixels(&pixmap) ? pixmap.addr() : nullptr;
}

gfx::pixel_buffer raster_target::read_pixels() const
{
    SkPixmap pixmap;
    if (!impl_->surface->peekPixels(&pixmap))
    {
        return {};
    }
    gfx::pixel_buffer result;
    result.width = pixel_width();
    result.height = pixel_height();
    result.row_bytes = std::size_t{result.width} * 4;
    result.data.resize(result.row_bytes * result.height);
    for (std::uint32_t y = 0; y < result.height; ++y)
    {
        std::memcpy(result.data.data() + y * result.row_bytes,
                    pixmap.addr(0, static_cast<int>(y)), result.row_bytes);
    }
    return result;
}

gfx::texture raster_target::texture() const
{
    return gfx::texture_access::make(
        impl_->surface->makeImageSnapshot(),
        logical_bounds(impl_->logical_width, impl_->logical_height));
}

bool raster_target::begin_frame(gfx::context& ctx)
{
    prepare_canvas(ctx, *impl_->surface, impl_->device_pixel_ratio);
    return true;
}

void raster_target::end_frame(gfx::context&) {}

struct texture_target::impl
{
    std::shared_ptr<gfx::render_device> device;
    sk_sp<SkSurface> surface;
    SkISize size;
    float device_pixel_ratio{1.0f};
    unit logical_width{};
    unit logical_height{};

    ~impl()
    {
        if (device)
        {
            device->activate();
        }
        surface.reset();
    }

    bool ensure_surface()
    {
        if (!device || !device->activate())
        {
            surface.reset();
            device = gfx::render_device::acquire();
            if (!device->activate())
            {
                return false;
            }
        }
        if (!surface)
        {
            surface = device->target(size.width(), size.height());
        }
        return surface != nullptr;
    }
};

texture_target::texture_target(unsigned width, unsigned height,
                               float device_pixel_ratio)
    : impl_{std::make_unique<impl>()}
{
    impl_->device = gfx::render_device::acquire();
    resize(width, height, device_pixel_ratio);
}

texture_target::~texture_target() = default;

void texture_target::resize(unsigned width, unsigned height,
                            float device_pixel_ratio)
{
    const float ratio = checked_ratio(device_pixel_ratio);
    impl_->size = pixel_size(width, height, ratio);
    impl_->device_pixel_ratio = ratio;
    if (impl_->device)
    {
        impl_->device->activate();
    }
    impl_->surface.reset();
    if (!impl_->ensure_surface())
    {
        throw std::runtime_error(
            "texture_target: cannot allocate a GPU surface");
    }
    impl_->logical_width = static_cast<unit>(width);
    impl_->logical_height = static_cast<unit>(height);
}

std::uint32_t texture_target::pixel_width() const
{
    return static_cast<std::uint32_t>(impl_->size.width());
}

std::uint32_t texture_target::pixel_height() const
{
    return static_cast<std::uint32_t>(impl_->size.height());
}

float texture_target::device_pixel_ratio() const
{
    return impl_->device_pixel_ratio;
}

gfx::texture texture_target::texture() const
{
    if (!impl_->surface || !impl_->device || !impl_->device->activate())
    {
        return {};
    }
    return gfx::texture_access::make(
        impl_->surface->makeImageSnapshot(),
        logical_bounds(impl_->logical_width, impl_->logical_height),
        impl_->device);
}

bool texture_target::begin_frame(gfx::context& ctx)
{
    if (!impl_->ensure_surface())
    {
        return false;
    }
    ctx.device = impl_->device;
    prepare_canvas(ctx, *impl_->surface, impl_->device_pixel_ratio);
    return true;
}

void texture_target::end_frame(gfx::context&)
{
    impl_->device->submit();
}

} // namespace circle
