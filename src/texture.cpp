#include "private/render_device.hpp"
#include "private/texture_backend.hpp"
#include <circle/texture.hpp>
#include <include/core/SkImageInfo.h>
#include <limits>

namespace circle::gfx {

texture_impl::~texture_impl()
{
    if (device)
    {
        device->activate();
    }
    image.reset();
}

texture::texture(std::shared_ptr<texture_impl> impl, rect area)
    : bounds(area), impl_(std::move(impl))
{
}

std::uint32_t texture::width() const
{
    return impl_ && impl_->image
               ? static_cast<std::uint32_t>(impl_->image->width())
               : 0;
}

std::uint32_t texture::height() const
{
    return impl_ && impl_->image
               ? static_cast<std::uint32_t>(impl_->image->height())
               : 0;
}

bool texture::gpu_backed() const
{
    return impl_ && impl_->image && impl_->image->isTextureBacked();
}

bool texture::shares_storage_with(const texture& other) const
{
    if (impl_ == other.impl_)
    {
        return true;
    }
    return impl_ && other.impl_ && impl_->image == other.impl_->image &&
           impl_->device == other.impl_->device;
}

pixel_buffer texture::read_pixels() const
{
    pixel_buffer result;
    if (!impl_ || !impl_->image)
    {
        return result;
    }
    if (impl_->device && !impl_->device->activate())
    {
        return result;
    }
    result.width = width();
    result.height = height();
    result.row_bytes = static_cast<std::size_t>(result.width) * 4;
    if (result.row_bytes != 0 &&
        result.height >
            std::numeric_limits<std::size_t>::max() / result.row_bytes)
    {
        return {};
    }
    result.data.resize(result.row_bytes * result.height);
    const auto info =
        SkImageInfo::Make(result.width, result.height, kRGBA_8888_SkColorType,
                          kPremul_SkAlphaType);
    if (!impl_->image->readPixels(
            impl_->device ? impl_->device->ganesh() : nullptr, info,
            result.data.data(), result.row_bytes, 0, 0))
    {
        return {};
    }
    return result;
}

texture texture_access::make(sk_sp<SkImage> image, rect bounds,
                             std::shared_ptr<render_device> device)
{
    if (!image)
    {
        return {};
    }
    auto impl = std::make_shared<texture_impl>();
    impl->device = std::move(device);
    impl->image = std::move(image);
    return texture(std::move(impl), bounds);
}

SkImage* texture_access::image(const texture& value)
{
    return value.impl_ ? value.impl_->image.get() : nullptr;
}

const sk_sp<SkImage>& texture_access::image_ref(const texture& value)
{
    static const sk_sp<SkImage> empty;
    return value.impl_ ? value.impl_->image : empty;
}

const std::shared_ptr<render_device>&
    texture_access::device(const texture& value)
{
    static const std::shared_ptr<render_device> empty;
    return value.impl_ ? value.impl_->device : empty;
}

} // namespace circle::gfx
