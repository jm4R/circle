#pragma once

#include <circle/utils/gfx.hpp>

#include <memory>

namespace circle::gfx {

// The parts of a context that only Circle uses.
struct context_access
{
    static circle::runtime*& runtime(context& ctx) { return ctx.runtime_; }
    static std::shared_ptr<render_device>& device(context& ctx)
    {
        return ctx.device_;
    }
};

inline circle::runtime*& runtime_of(context& ctx)
{
    return context_access::runtime(ctx);
}
inline circle::runtime* runtime_of(const context& ctx)
{
    return context_access::runtime(const_cast<context&>(ctx));
}
// Null for a context that draws on the CPU.
inline std::shared_ptr<render_device>& device_of(context& ctx)
{
    return context_access::device(ctx);
}
inline const std::shared_ptr<render_device>& device_of(const context& ctx)
{
    return context_access::device(const_cast<context&>(ctx));
}

} // namespace circle::gfx
