#pragma once

#include <circle/opengl.hpp>

#include <memory>

namespace circle::detail {

enum class current_gl_state_policy
{
    preserve,
    host_resets
};

class current_opengl_session
{
public:
    current_opengl_session(void* context_identity,
                           current_gl_state_policy policy);
    ~current_opengl_session();

    current_opengl_session(const current_opengl_session&) = delete;
    current_opengl_session& operator=(const current_opengl_session&) = delete;

    external_opengl_device& device();
    external_opengl_framebuffer framebuffer(int logical_width,
                                            int logical_height,
                                            float device_pixel_ratio) const;
    bool current() const;
    const void* shared_device_identity() const;
    unsigned preservation_query_count() const;
    void abandon() noexcept;

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace circle::detail
