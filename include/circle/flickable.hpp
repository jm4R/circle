#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>

#include <utility>

namespace circle {

class CIRCLE_API flickable : public item
{
public: /*properties*/
    property<unit> content_width{0};
    property<unit> content_height{0};
    property<unit> content_x{0};
    property<unit> content_y{0};

public:
    flickable();

    bool is_mouse_target() const override;

protected:
    void render_content(gfx::context ctx) override;
    void on_event(event& ev) override;
    void draw(gfx::context ctx) override;
    std::pair<float, float> to_children_space(float local_x,
                                              float local_y) const override;
    std::pair<float, float> from_children_space(float child_x,
                                                float child_y) const override;

private:
    bool can_scroll_horizontally() const;
    bool can_scroll_vertically() const;
    void clamp_content_position();

    bool dragging_{false};
    float drag_last_x_{0.0f};
    float drag_last_y_{0.0f};

    friend class scroll_area;
};

} // namespace circle
