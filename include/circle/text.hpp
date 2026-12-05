#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>

#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace circle {

namespace detail {
class text_layout;
}
class CIRCLE_API text_item : public item
{
public:
    enum wrap_mode_t
    {
        no_wrap,
        word_wrap,
        wrap_anywhere,
        wrap,
    };

    enum horizontal_alignment_t
    {
        align_left,
        align_right,
        align_hcenter
    };
    enum vertical_alignment_t
    {
        align_top,
        align_bottom,
        align_vcenter
    };
    enum font_size_mode_t
    {
        fixed_size,
        horizontal_fit,
        vertical_fit,
        fit
    };
    enum style_t
    {
        normal,
        outline,
        raised,
        sunken
    };

public: /*properties*/
    circle::font font;
    property<circle::color> color{circle::black};
    property<std::string> text;
    property<std::string>& value{text};
    property<wrap_mode_t> wrap_mode{no_wrap};
    // Right-to-left text aligns right while this has not been assigned, as
    // in Qt; effective_horizontal_alignment reports the result.
    property<horizontal_alignment_t> horizontal_alignment{align_left};
    property<vertical_alignment_t> vertical_alignment{align_top};
    property<font_size_mode_t> font_size_mode{fixed_size};
    property<int> minimum_pixel_size{12};
    property<int> minimum_point_size{12};
    property<style_t> style{normal};
    // Lines beyond this count are not shown; zero or negative shows all.
    property<int> maximum_line_count{std::numeric_limits<int>::max()};
    property<circle::color> style_color{black};

    const read_only_property<horizontal_alignment_t>
        effective_horizontal_alignment{effective_horizontal_alignment_};
    const read_only_property<int> line_count{line_count_};

public:
    explicit text_item();
    ~text_item() override;

    // Forgets an assigned alignment so the text direction decides again.
    void reset_horizontal_alignment();

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;

private:
    void recalculate_size();

private:
    void update_effective_alignment();

    property<horizontal_alignment_t> effective_horizontal_alignment_{
        align_left};
    property<int> line_count_{1};
    bool explicit_horizontal_alignment_{false};
    bool right_to_left_{false};
    std::size_t visible_line_count_{};
    unit text_width_{};
    unit text_height_{};
    float render_font_size_{};
    std::string display_text_;
    std::unique_ptr<detail::text_layout> layout_;
    bool recalculating_{false};
};

using text = text_item;

} // namespace circle
