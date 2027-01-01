#pragma once

#include <circle/image_cache.hpp>

#include <include/core/SkImage.h>
#include <include/core/SkRefCnt.h>

#include <cstddef>
#include <string>

namespace circle {
class runtime;
}

namespace circle::detail {

// Reads and decodes an image file into premultiplied raster pixels. Safe on
// any thread; the image is null on I/O or decode failure.
struct decoded_image
{
    sk_sp<SkImage> image;
    // Not decoded, because the pixels would exceed the limit.
    bool too_large{};
};
decoded_image decode_image_file(const std::string& path,
                                std::size_t allocation_limit);

// The limit of the runtime, or the default without one.
std::size_t image_allocation_limit(runtime* services);

std::string image_failure(const std::string& path, bool too_large);

struct image_cache_access
{
    static sk_sp<SkImage> find(image_cache& cache, const std::string& source);
    static void insert(image_cache& cache, const std::string& source,
                       sk_sp<SkImage> image);
};

} // namespace circle::detail
