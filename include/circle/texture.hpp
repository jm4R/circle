#pragma once

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace circle::gfx {

enum class pixel_format
{
    rgba8888_premultiplied
};

struct pixel_buffer
{
    std::vector<std::byte> data;
    std::uint32_t width{};
    std::uint32_t height{};
    std::size_t row_bytes{};
    pixel_format format{pixel_format::rgba8888_premultiplied};

    explicit operator bool() const
    {
        return width != 0 && height != 0 && data.size() >= row_bytes * height;
    }
};

struct texture_impl;

class CIRCLE_API texture
{
public:
    rect bounds;

    texture() = default;
    texture(const texture&) = default;
    texture(texture&&) noexcept = default;
    texture& operator=(const texture&) = default;
    texture& operator=(texture&&) noexcept = default;
    ~texture() = default;

    explicit operator bool() const { return impl_ != nullptr; }
    std::uint32_t width() const;
    std::uint32_t height() const;
    bool gpu_backed() const;
    bool shares_storage_with(const texture& other) const;

    // Explicit synchronous GPU-to-CPU readback. Frame presentation does not
    // use this path.
    pixel_buffer read_pixels() const;

private:
    explicit texture(std::shared_ptr<texture_impl> impl, rect bounds);
    std::shared_ptr<texture_impl> impl_;
    friend struct texture_access;
};

} // namespace circle::gfx
