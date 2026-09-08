#pragma once

#include <circle/texture.hpp>
#include <include/core/SkImage.h>

namespace circle::gfx {

class render_device;

struct texture_impl
{
    std::shared_ptr<render_device> device;
    sk_sp<SkImage> image;
    ~texture_impl();
};

struct texture_access
{
    static texture make(sk_sp<SkImage> image, rect bounds,
                        std::shared_ptr<render_device> device = {});
    static SkImage* image(const texture& value);
    static const sk_sp<SkImage>& image_ref(const texture& value);
    static const std::shared_ptr<render_device>& device(const texture& value);
};

} // namespace circle::gfx
