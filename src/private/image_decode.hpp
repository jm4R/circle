#pragma once

#include <circle/image_cache.hpp>

#include <include/core/SkImage.h>
#include <include/core/SkRefCnt.h>

#include <string>

namespace circle::detail {

// Reads and decodes an image file into premultiplied raster pixels. Safe on
// any thread; returns null on I/O or decode failure.
sk_sp<SkImage> decode_image_file(const std::string& path);

struct image_cache_access
{
    static sk_sp<SkImage> find(image_cache& cache, const std::string& source);
    static void insert(image_cache& cache, const std::string& source,
                       sk_sp<SkImage> image);
};

} // namespace circle::detail
