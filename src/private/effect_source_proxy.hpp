#pragma once

#include <circle/shader_effect_source.hpp>
#include <functional>

namespace circle::detail {

// Mirrors Qt's source proxy: prefer a provider, otherwise own a source item.
class effect_source_proxy
{
public:
    void set_source(item_ptr source, std::function<void()> changed);
    gfx::texture get(gfx::context ctx, rect area = {});
    bool active() const { return proxy_ != nullptr; }

private:
    item_ptr source_;
    scoped_connection changed_;
    scoped_connection destroyed_;
    std::unique_ptr<shader_effect_source> proxy_;
};
} // namespace circle::detail
