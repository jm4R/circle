#include <circle/controls/label.hpp>

#include <circle/theme.hpp>
#include <circle/window.hpp>

namespace circle {

label::label()
{
    color = light_theme().foreground;
    font.pixel_size = light_theme().control_font_size;
    enabled.value_changed() += [this] { on_theme_changed(); };
}

void label::on_theme_changed()
{
    const auto palette = window() ? *window()->theme : light_theme();
    color = enabled ? palette.foreground : palette.foreground_disabled;
    font.pixel_size = palette.control_font_size;
}

} // namespace circle
