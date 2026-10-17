#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>
#include <vector>

namespace circle {
struct shader_effect_impl;

class CIRCLE_API shader_effect : public item
{
public:
    enum status_t
    {
        uncompiled,
        compiled,
        error
    };

private:
    property<status_t> status_{uncompiled};
    property<std::string> log_;

public:
    property<std::string> fragment_shader;
    property<bool> blending{true};
    const read_only_property<status_t> status{status_};
    const read_only_property<std::string> log{log_};
    shader_effect();
    ~shader_effect() override;
    void set_uniform(std::string name, std::vector<float> values);
    void set_uniform(std::string name, unit value);
    void set_uniform(std::string name, color value);
    void bind_uniform(std::string name, const property<unit>& value);
    void bind_uniform(std::string name, const read_only_property<unit>& value);
    void set_sampler(std::string name, item_ptr source);

protected:
    void polish() override;
    void draw(gfx::context ctx) override;

private:
    void compile();
    std::unique_ptr<shader_effect_impl> impl_;
};
} // namespace circle
