#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>

#include <string>

namespace circle {
class text : public item
{
public: /*properties*/
    circle::font font;
    property<circle::color> color;
    property<std::string> value;

public:
    explicit text();

protected:
    void draw(gfx::context ctx) override;

private:
    void recalculate_size();

private:
    unit text_width_{};
    unit text_height_{};
    bool size_dirty_{true};
};

} // namespace circle