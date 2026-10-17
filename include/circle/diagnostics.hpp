#pragma once

#include <circle/export.hpp>

#include <functional>
#include <string>

namespace circle {

enum class diagnostic_category
{
    anchors,
    focus,
    resources,
    other
};

struct diagnostic
{
    diagnostic_category category{diagnostic_category::other};
    std::string message;
};

using diagnostic_handler = std::function<void(const diagnostic&)>;

// Contract violations that Qt Quick reports as runtime warnings are delivered
// synchronously, on the thread that detected them, to one process-wide
// handler. The default handler writes "circle: <message>" to stderr. Passing
// an empty handler restores the default. Returns the previous handler.
CIRCLE_API diagnostic_handler set_diagnostic_handler(diagnostic_handler handler);
CIRCLE_API void report_diagnostic(const diagnostic& value);

} // namespace circle
