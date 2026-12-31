#include <circle/behavior.hpp>
#include <circle/object.hpp>

namespace circle {

object::object() = default;
object::~object() = default;

bool object::drawable() const
{
    return false;
}

void object::on_event(event& ev)
{
    // empty by defult
}

} // namespace circle
