#include <circle/behavior.hpp>
#include <circle/object.hpp>

namespace circle {

object::object() = default;
object::~object() = default;

behavior& object::behavior_on(property<unit>& target,
                              ptr<number_animation> animation)
{
    auto value = std::make_unique<behavior>(target, std::move(animation));
    auto& result = *value;
    behaviors_.push_back(std::move(value));
    return result;
}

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
