#include <circle/diagnostics.hpp>

#include <cstdio>
#include <mutex>
#include <utility>

namespace circle {

namespace {

std::mutex& handler_mutex()
{
    static std::mutex value;
    return value;
}

diagnostic_handler& installed_handler()
{
    static diagnostic_handler value;
    return value;
}

} // namespace

diagnostic_handler set_diagnostic_handler(diagnostic_handler handler)
{
    std::lock_guard lock{handler_mutex()};
    return std::exchange(installed_handler(), std::move(handler));
}

void report_diagnostic(const diagnostic& value)
{
    diagnostic_handler handler;
    {
        std::lock_guard lock{handler_mutex()};
        handler = installed_handler();
    }
    if (handler)
    {
        handler(value);
        return;
    }
    std::fprintf(stderr, "circle: %s\n", value.message.c_str());
}

} // namespace circle
