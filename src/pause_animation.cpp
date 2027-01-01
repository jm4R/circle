#include <circle/color_animation.hpp>

namespace circle {

pause_animation::pause_animation()
{
    set_output([](unit) {});
}

pause_animation::pause_animation(circle::runtime& owner)
    : number_animation{owner}
{
    set_output([](unit) {});
}

} // namespace circle
