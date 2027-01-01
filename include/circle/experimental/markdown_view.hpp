#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>
#include <circle/tap_handler.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circle::detail {
class markdown_layout;
}

namespace circle::experimental {

// Shows a Markdown document. Experimental: the interface may change in any
// version, and it is not part of circle/all.hpp.
//
// The text wraps at the width of the item, and implicit_height is the height
// it needs there, so that a flickable or scroll_area can scroll it.
class CIRCLE_API markdown_view : public item
{
public:
    struct heading
    {
        std::string text;
        // What a link to the heading has after "#", as on GitHub.
        std::string anchor;
        // 1 to 6.
        int level{};
        unit y{};
    };

public: /*properties*/
    property<std::string> text;
    // Font of ordinary text. Headings and code have sizes relative to it.
    circle::font font;
    // A font with letters of equal width; the default font if it is missing.
    property<std::string> code_font_family;
    property<circle::color> color;
    property<circle::color> link_color;
    // Target of the link under the pointer, or empty.
    readonly_property<std::string, markdown_view> hovered_link;

public: /*signals*/
    // The view opens nothing itself, also for links to its own headings.
    signal<const std::string&> link_activated;
    signal<const std::string&> link_hovered;

public:
    markdown_view();
    ~markdown_view() override;

    // Target of the link at a point of the item, or empty.
    std::string link_at(unit x, unit y) const;
    // In the order of the document.
    std::vector<heading> headings() const;
    // Top of the heading with the anchor, given without "#".
    std::optional<unit> anchor_position(std::string_view anchor) const;

    void describe_accessibility(
        accessible_description& description) const override;
    void collect_accessible_children(
        std::vector<accessible_node>& nodes) const override;

    bool is_mouse_target() const override { return *enabled; }

protected:
    void draw(gfx::context ctx) override;
    void on_theme_changed() override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;

private:
    void update_document();
    void update_width();
    void set_hovered_link(int link);

    detail::theme_follower<circle::color> themed_color_{color};
    detail::theme_follower<circle::color> themed_link_color_{link_color};
    detail::theme_follower<int> themed_pixel_size_{font.pixel_size};
    detail::theme_follower<std::string> themed_font_family_{font.family};
    detail::theme_follower<font_weight> themed_font_weight_{font.weight};
    std::unique_ptr<detail::markdown_layout> layout_;
    unit arranged_width_{};
    bool updating_{};
    int hovered_index_{-1};
    ptr<tap_handler> taps_;
};

} // namespace circle::experimental
