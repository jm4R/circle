#pragma once

#include <circle/export.hpp>

#include <cstddef>
#include <memory>
#include <string>

namespace circle {

namespace detail {
struct image_cache_impl;
struct image_cache_access;
} // namespace detail

// Decoded images of one runtime, keyed by source path and bounded by the
// bytes of their pixels; the least recently used entries are evicted first.
// Images still shown keep their pixels alive after eviction.
class CIRCLE_API image_cache
{
public:
    static constexpr std::size_t default_capacity = 64u * 1024u * 1024u;
    static constexpr std::size_t default_allocation_limit =
        256u * 1024u * 1024u;

    image_cache();
    ~image_cache();
    image_cache(const image_cache&) = delete;
    image_cache& operator=(const image_cache&) = delete;

    void set_capacity(std::size_t bytes);
    std::size_t capacity() const;
    // Bytes of decoded pixels currently cached.
    std::size_t size() const;
    std::size_t count() const;
    void clear();
    // Most bytes of pixels a single image may take, cached or not, at four
    // bytes each. A tiny file can claim enormous dimensions, so larger images
    // fail to load. Zero allows any size, as in QImageReader.
    void set_allocation_limit(std::size_t bytes);
    std::size_t allocation_limit() const;
    // Drops one source, e.g. after the file changed on disk.
    void remove(const std::string& source);

private:
    std::unique_ptr<detail::image_cache_impl> impl_;

    friend struct detail::image_cache_access;
};

} // namespace circle
