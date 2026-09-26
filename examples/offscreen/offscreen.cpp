// Renders a controls scene into a CPU framebuffer without opening a window
// and writes it as a binary PPM image: circle-offscreen [output.ppm]

#include <circle/application.hpp>
#include <circle/column.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/slider.hpp>
#include <circle/render_target.hpp>
#include <circle/scene.hpp>

#include <cstdint>
#include <fstream>
#include <iostream>

using namespace circle;

namespace {

bool write_ppm(const raster_target& target, const char* path)
{
    std::ofstream output(path, std::ios::binary);
    output << "P6\n"
           << target.pixel_width() << ' ' << target.pixel_height() << "\n255\n";
    const auto* rows = static_cast<const std::uint8_t*>(target.pixels());
    for (std::uint32_t y = 0; y < target.pixel_height(); ++y)
    {
        const auto* row = rows + y * target.row_bytes();
        for (std::uint32_t x = 0; x < target.pixel_width(); ++x)
        {
            // The themed background is opaque, so premultiplied RGB is final.
            output.write(reinterpret_cast<const char*>(row + x * 4), 3);
        }
    }
    return static_cast<bool>(output);
}

} // namespace

int main(int argc, char* argv[])
try
{
    const char* path = argc > 1 ? argv[1] : "offscreen.ppm";

    application app;
    scene view{320, 180};
    // Nothing advances animations without application::exec(), so show the
    // settled control states directly.
    auto palette = dark_theme();
    palette.animations_enabled = false;
    view.theme = palette;

    auto layout = view.content_item->add<column>();
    layout->padding = 16;
    layout->spacing = 12;

    auto action = layout->add<button>();
    action->text = "Rendered offscreen";
    auto option = layout->add<check_box>();
    option->text = "No window was created";
    option->checked = true;
    auto level = layout->add<slider>();
    level->width = 200;
    level->value = 0.25f;

    raster_target target{320, 180, 2.0f};
    int frames = 0;
    view.update_requested.connect([] { std::cout << "update requested\n"; });
    view.frame_rendered.connect([&] { ++frames; });

    view.render_if_needed(target);
    level->value = 0.75f;
    view.render_if_needed(target);
    std::cout << frames << " frames, " << target.pixel_width() << 'x'
              << target.pixel_height() << " pixels\n";

    return write_ppm(target, path) ? 0 : 1;
}
catch (const std::exception& error)
{
    std::cerr << "Circle: " << error.what() << '\n';
    return 1;
}
