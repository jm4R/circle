#include <circle/object.hpp>

namespace circle {

bool object::drawable() const
{
    return false;
}

void object::set_window(window* win)
{
    window_ = win;
}

void object::on_event(const event& ev)
{
    // empty by defult
}

} // namespace circle