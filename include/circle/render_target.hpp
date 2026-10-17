#pragma once

#include <circle/export.hpp>

#include <circle/texture.hpp>
#include <circle/utils/gfx.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace circle {

class scene;

// A destination for scene frames. Targets are driven by scene::render(); they
// hold pixels, not scene state such as theme, focus or popups.
class CIRCLE_API render_target
{
public:
    virtual ~render_target();

    render_target(const render_target&) = delete;
    render_target& operator=(const render_target&) = delete;

protected:
    render_target() = default;

    // Internal rendering SPI for target implementations. Integrators should
    // normally use raster_target, texture_target or external_opengl_target;
    // gfx::context is deliberately not a stable public backend abstraction.
    // Fills ctx with a canvas scaled from logical to pixel coordinates.
    // Returning false (zero-sized, minimized, lost) leaves the scene pending.
    virtual bool begin_frame(gfx::context& ctx) = 0;
    virtual void end_frame(gfx::context& ctx) = 0;
    // Releases frame-scoped state without submitting or presenting. Called
    // after a successful begin_frame() when rendering cannot be completed.
    virtual void abort_frame(gfx::context& /*ctx*/) noexcept {}

    friend class scene;
};

// CPU framebuffer in gfx::pixel_format::rgba8888_premultiplied layout.
class CIRCLE_API raster_target : public render_target
{
public:
    // Owns a buffer of ceil(width * dpr) x ceil(height * dpr) pixels.
    raster_target(unsigned width, unsigned height,
                  float device_pixel_ratio = 1.0f);
    // Renders into caller-owned memory, which must outlive this target and
    // is never freed by it.
    raster_target(void* pixels, std::uint32_t pixel_width,
                  std::uint32_t pixel_height, std::size_t row_bytes,
                  float device_pixel_ratio = 1.0f);
    ~raster_target() override;

    // Only valid for owned buffers; the contents are discarded.
    void resize(unsigned width, unsigned height,
                float device_pixel_ratio = 1.0f);

    std::uint32_t pixel_width() const;
    std::uint32_t pixel_height() const;
    std::size_t row_bytes() const;
    float device_pixel_ratio() const;
    const void* pixels() const;

    gfx::pixel_buffer read_pixels() const;
    gfx::texture texture() const;

protected:
    bool begin_frame(gfx::context& ctx) override;
    void end_frame(gfx::context& ctx) override;

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

// GPU-backed offscreen surface on Circle's shared SDL/OpenGL device. SDL's
// video subsystem must already be initialized. Throws std::runtime_error when
// no GPU device is available instead of silently falling back to the CPU.
class CIRCLE_API texture_target : public render_target
{
public:
    texture_target(unsigned width, unsigned height,
                   float device_pixel_ratio = 1.0f);
    ~texture_target() override;

    void resize(unsigned width, unsigned height,
                float device_pixel_ratio = 1.0f);

    std::uint32_t pixel_width() const;
    std::uint32_t pixel_height() const;
    float device_pixel_ratio() const;

    // The last rendered frame; stays GPU-backed.
    gfx::texture texture() const;

protected:
    bool begin_frame(gfx::context& ctx) override;
    void end_frame(gfx::context& ctx) override;

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace circle
