#include <circle/controls/label.hpp>

#include <circle/scene.hpp>
#include <circle/theme.hpp>

namespace circle {
label::label()
{
    themed_color_.apply(light_theme().foreground);
    themed_pixel_size_.apply(light_theme().control_font_size);
    enabled.value_changed() += [this] { on_theme_changed(); };
}

void label::on_theme_changed()
{
    const auto palette = scene() ? *scene()->theme : light_theme();
    themed_color_.apply(enabled ? palette.foreground
                                : palette.foreground_disabled);
    themed_pixel_size_.apply(palette.control_font_size);
}

} // namespace circle
