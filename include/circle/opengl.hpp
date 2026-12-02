#pragma once

#include <circle/export.hpp>

#include <circle/render_target.hpp>

#include <cstdint>
#include <memory>
#include <string>

namespace circle {

// Native OpenGL integration for host-owned contexts and framebuffers. All
// callbacks run synchronously on the device construction thread and must not
// throw. The host keeps user_data and every referenced native object alive
// until all targets are destroyed and the device is invalidated or destroyed.
enum class external_opengl_api
{
    desktop,
    es
};

enum class external_opengl_origin
{
    top_left,
    bottom_left
};

enum class external_opengl_format
{
    rgba8
};

using opengl_proc = void (*)();

struct external_opengl_context_descriptor
{
    void* user_data{};
    bool (*make_current)(void* user_data){};
    opengl_proc (*get_proc_address)(void* user_data, const char* name){};
    bool (*is_valid)(void* user_data){};
    void (*clear_current)(void* user_data){};
    void (*submit)(void* user_data){};
    // Optional paired callbacks. They bracket every render/readback operation
    // so the host can preserve the GL state on which its own renderer relies.
    void (*save_state)(void* user_data){};
    void (*restore_state)(void* user_data){};
    external_opengl_api api{external_opengl_api::desktop};
    std::uint64_t identity{};
    const char* renderer_name{};
};

struct external_opengl_framebuffer
{
    std::uint32_t framebuffer{};
    std::uint32_t pixel_width{};
    std::uint32_t pixel_height{};
    float device_pixel_ratio{1.0f};
    std::uint32_t sample_count{};
    std::uint32_t stencil_bits{};
    external_opengl_format format{external_opengl_format::rgba8};
    external_opengl_origin origin{external_opengl_origin::bottom_left};
};

class external_opengl_target;

class CIRCLE_API external_opengl_device
{
public:
    explicit external_opengl_device(
        external_opengl_context_descriptor descriptor);
    ~external_opengl_device();

    external_opengl_device(const external_opengl_device&) = delete;
    external_opengl_device& operator=(const external_opengl_device&) = delete;
    external_opengl_device(external_opengl_device&&) noexcept;
    external_opengl_device& operator=(external_opengl_device&&) noexcept;

    // All operations are thread-affine to the construction thread.
    bool valid() const;
    // Call before destroying or replacing the host context. Idempotent.
    void invalidate();
    std::uint64_t identity() const;
    const std::string& renderer_name() const;

private:
    void release() noexcept;
    external_opengl_device(external_opengl_context_descriptor descriptor,
                           std::shared_ptr<gfx::render_device> device);

    struct impl;
    std::shared_ptr<impl> impl_;
    friend class external_opengl_target;
    friend struct external_opengl_device_access;
};

class CIRCLE_API external_opengl_target : public render_target
{
public:
    external_opengl_target(external_opengl_device& device,
                           external_opengl_framebuffer framebuffer);
    ~external_opengl_target() override;

    external_opengl_target(const external_opengl_target&) = delete;
    external_opengl_target& operator=(const external_opengl_target&) = delete;
    // Replace the host FBO metadata after resize, DPR or attachment changes.
    // The framebuffer and its attachments remain owned by the host.
    void set_framebuffer(external_opengl_framebuffer framebuffer);
    external_opengl_framebuffer framebuffer() const;
    bool available() const;

    // Explicit synchronous readback of the last completed frame.
    gfx::pixel_buffer read_pixels() const;

protected:
    bool begin_frame(gfx::context& ctx) override;
    void end_frame(gfx::context& ctx) override;
    void abort_frame(gfx::context& ctx) noexcept override;

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace circle
