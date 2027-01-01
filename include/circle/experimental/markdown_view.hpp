#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/controls/menu.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>
#include <circle/tap_handler.hpp>

#include <cstddef>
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
//
// Selection works as in text_edit. Its positions count UTF-16 code units of the
// text without formatting, which has a line break between blocks and a tab
// between the cells of a table.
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

    // With a mouse or pen. A finger scrolls, and selects a word when held.
    property<bool> select_by_mouse{true};
    // Keeps the selection when the view loses focus.
    property<bool> persistent_selection{false};
    property<bool> active_focus_on_press{true};
    property<circle::color> selection_color;
    readonly_property<int, markdown_view> length{0};
    readonly_property<int, markdown_view> selection_start{0};
    readonly_property<int, markdown_view> selection_end{0};
    readonly_property<std::string, markdown_view> selected_text;

public: /*signals*/
    // The view opens nothing itself, also for links to its own headings.
    signal<const std::string&> link_activated;
    signal<const std::string&> link_hovered;

public:
    markdown_view();
    ~markdown_view() override;

    void select(int start, int end);
    void select_all();
    void select_word();
    void deselect();
    // Puts the selected text on the clipboard.
    void copy();
    std::string get_text(int start, int end) const;
    int position_at(unit x, unit y) const;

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
    void update_cursor_shape();
    void handle_pointer(pointer_event& ev);
    void begin_selection(const pointer_event& ev, std::size_t byte);
    void drag_selection(std::size_t byte);
    void set_selection(std::size_t anchor, std::size_t cursor);
    void handle_key(key_event& ev);
    void open_context_menu(point scene_position, bool selects_word);
    void create_context_menu();
    bool has_selection() const { return anchor_ != cursor_; }

    detail::theme_follower<circle::color> themed_color_{color};
    detail::theme_follower<circle::color> themed_link_color_{link_color};
    detail::theme_follower<circle::color> themed_selection_color_{
        selection_color};
    detail::theme_follower<int> themed_pixel_size_{font.pixel_size};
    detail::theme_follower<std::string> themed_font_family_{font.family};
    detail::theme_follower<font_weight> themed_font_weight_{font.weight};
    std::unique_ptr<detail::markdown_layout> layout_;
    unit arranged_width_{};
    bool updating_{};
    int hovered_index_{-1};
    // Bytes of the text without formatting.
    std::size_t anchor_{};
    std::size_t cursor_{};
    std::size_t drag_start_{};
    std::size_t drag_end_{};
    bool selecting_{};
    bool selecting_words_{};
    bool selection_held_by_menu_{};
    // About the last press.
    bool touched_{};
    bool press_selects_{};
    ptr<tap_handler> taps_;
    ptr<menu> context_menu_;
    tracking_ptr<menu_item> copy_item_;
    tracking_ptr<menu_item> select_all_item_;
};

} // namespace circle::experimental
