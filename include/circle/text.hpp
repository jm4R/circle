#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace circle {
class text_item : public item
{
public:
    enum wrap_mode_t
    {
        no_wrap,
        word_wrap,
        wrap_anywhere,
        wrap,
    };

public: /*properties*/
    circle::font font;
    property<circle::color> color;
    property<std::string> text;
    property<std::string>& value{text};
    property<wrap_mode_t> wrap_mode{no_wrap};

public:
    explicit text_item();

protected:
    void draw(gfx::context ctx) override;

private:
    void recalculate_size();

private:
    struct line_span
    {
        std::size_t start;
        std::size_t length;
    };

    unit text_width_{};
    unit text_height_{};
    std::vector<line_span> lines_;
    bool recalculating_{false};
};

using text = text_item;

} // namespace circle
