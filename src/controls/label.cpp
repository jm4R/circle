#include <circle/controls/label.hpp>

#include <circle/scene.hpp>
#include <circle/theme.hpp>

namespace circle {
namespace {

template <typename T>
void follow_theme(property<T>& target, T& applied, T next)
{
    if (*target == applied)
    {
        target = next;
    }
    applied = next;
}

} // namespace

label::label()
{
    color = light_theme().foreground;
    font.pixel_size = light_theme().control_font_size;
    applied_color_ = *color;
    applied_pixel_size_ = *font.pixel_size;
    enabled.value_changed() += [this] { on_theme_changed(); };
}

void label::on_theme_changed()
{
    const auto palette = scene() ? *scene()->theme : light_theme();
    follow_theme(color, applied_color_,
                 enabled ? palette.foreground : palette.foreground_disabled);
    follow_theme(font.pixel_size, applied_pixel_size_,
                 palette.control_font_size);
}

} // namespace circle
