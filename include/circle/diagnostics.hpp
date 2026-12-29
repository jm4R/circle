#pragma once

#include <circle/export.hpp>
#include <circle/reactive/binding_loop.hpp>

#include <functional>
#include <string>

namespace circle {

enum class diagnostic_category
{
    anchors,
    bindings,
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
CIRCLE_API diagnostic_handler
    set_diagnostic_handler(diagnostic_handler handler);
CIRCLE_API void report_diagnostic(const diagnostic& value);
CIRCLE_API void report_binding_loop(const binding_location& location);

#if CIRCLE_BINDING_LOOP_CHECK
namespace detail {
// Properties are templates, so each module that uses them has its own loop
// handler. Including this header routes the module's loops to diagnostics.
inline const binding_loop_handler replaced_binding_loop_handler =
    set_binding_loop_handler(&report_binding_loop);
} // namespace detail
#endif

} // namespace circle
