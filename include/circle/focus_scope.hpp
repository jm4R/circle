#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

namespace circle {

// QML FocusScope: keeps one requested-focus child of its own and forwards
// active focus to it when the scope itself receives active focus.
class CIRCLE_API focus_scope : public item
{
public:
    focus_scope();
};

} // namespace circle
