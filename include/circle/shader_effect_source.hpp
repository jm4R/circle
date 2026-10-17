#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

namespace circle {

struct shader_effect_source_impl;

class CIRCLE_API shader_effect_source : public item
{
public:
    property<item_ptr> source_item;
    property<rect> source_rect;
    property<size> texture_size;
    property<bool> live{true};
    property<bool> hide_source{false};
    property<bool> recursive{false};
    property<bool> smooth{true};
    signal<> scheduled_update_completed;

    shader_effect_source();
    ~shader_effect_source() override;
    void schedule_update();
    gfx::texture texture(gfx::context ctx) override;
    bool is_texture_provider() const override { return true; }

protected:
    void draw(gfx::context ctx) override;

private:
    gfx::texture capture_texture(gfx::context ctx);
    void update_source();
    void update_feedback();
    void update_hidden_source();
    std::unique_ptr<shader_effect_source_impl> impl_;
};

} // namespace circle
