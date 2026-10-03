#pragma once

#include <circle/embedded_view.hpp>

namespace circle {

struct embedded_view_test_access
{
    static void use_raster(embedded_view& view, unsigned width,
                           unsigned height, float dpr = 1)
    {
        view.set_raster_target_for_test(width, height, dpr);

    }
    static const void* opengl_device_identity(const embedded_view& view)
    {
        return view.opengl_device_identity_for_test();

    }
    static unsigned preservation_queries(const embedded_view& view)
    {
        return view.opengl_preservation_queries_for_test();

    }
};

} // namespace circle
