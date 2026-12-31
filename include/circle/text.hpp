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

class SkFont;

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

    // The names hide circle::alignment_flag in derived components, so the
    // values match it, as in Qt, and also work as layout hints.
    enum horizontal_alignment_t : std::uint32_t
    {
        align_left = circle::align_left,
        align_right = circle::align_right,
        align_hcenter = circle::align_hcenter
    };
    enum vertical_alignment_t : std::uint32_t
    {
        align_top = circle::align_top,
        align_bottom = circle::align_bottom,
        align_vcenter = circle::align_vcenter
    };
    friend constexpr std::uint32_t operator|(horizontal_alignment_t lhs,
                                             vertical_alignment_t rhs)
    {
        return static_cast<std::uint32_t>(lhs) |
               static_cast<std::uint32_t>(rhs);
    }
    friend constexpr std::uint32_t operator|(vertical_alignment_t lhs,
                                             horizontal_alignment_t rhs)
    {
        return rhs | lhs;
    }
    enum font_size_mode_t
    {
        fixed_size,
        horizontal_fit,
        vertical_fit,
        fit
    };
    enum elide_mode_t
    {
        elide_left,
        elide_right,
        elide_middle,
        elide_none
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
    property<wrap_mode_t> wrap_mode{no_wrap};
    property<horizontal_alignment_t> horizontal_alignment{align_left};
    // Turns align_left into align_right for right-to-left text;
    // effective_horizontal_alignment reports the result.
    property<bool> align_by_text_direction{true};
    property<vertical_alignment_t> vertical_alignment{align_top};
    property<font_size_mode_t> font_size_mode{fixed_size};
    property<int> minimum_pixel_size{12};
    property<int> minimum_point_size{12};
    property<style_t> style{normal};
    // Lines beyond this count are not shown; zero or negative shows all.
    property<int> maximum_line_count{std::numeric_limits<int>::max()};
    property<circle::color> style_color{black};
    // Shortens a single line that exceeds the width; elide_right also ends
    // the last line that fits the height or maximum_line_count.
    property<elide_mode_t> elide{elide_none};

    readonly_property<horizontal_alignment_t, text_item>
        effective_horizontal_alignment{align_left};
    readonly_property<int, text_item> line_count{1};
    // Whether some of the text is elided or left out.
    readonly_property<bool, text_item> truncated{false};

public:
    explicit text_item();
    ~text_item() override;

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;

private:
    void recalculate_size();
    // Lays the text out for the current size and publishes the implicit size;
    // returns whether that changed the size it was laid out for.
    bool update_layout(gfx::font_context font_context);
    void elide_last_line(const SkFont& font, float available_width);

private:
    void update_effective_alignment();
    void update_baseline();
    float vertical_offset() const;

    bool right_to_left_{false};
    std::size_t visible_line_count_{};
    bool text_left_out_{false};
    unit text_height_{};
    float render_font_size_{};
    float ascent_{};
    std::string display_text_;
    std::unique_ptr<detail::text_layout> layout_;
    // Replaces the last visible line.
    std::unique_ptr<detail::text_layout> elided_line_;
    bool recalculating_{false};
};

using text = text_item;

} // namespace circle
