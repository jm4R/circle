#include <circle/application.hpp>
#include <circle/window.hpp>

#include <cstdio>
#include <cstdlib>

namespace {

void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

} // namespace

int main()
{
    using namespace circle;

    application application;
    window window{320, 200};
    const auto& value = window.screen;

    require(*value.width > 0 && *value.height > 0,
            "Screen did not publish display dimensions");
    require(*value.desktop_available_width > 0 &&
                *value.desktop_available_height > 0,
            "Screen did not publish available desktop dimensions");
    require(*value.virtual_width >= *value.width &&
                *value.virtual_height >= *value.height,
            "Virtual desktop does not contain the current screen");
    require(*value.device_pixel_ratio > 0.0f &&
                *value.logical_pixel_density > 0.0f &&
                *value.pixel_density > 0.0f,
            "Screen did not publish usable density metrics");

    std::puts("Screen metrics checks passed");
}
