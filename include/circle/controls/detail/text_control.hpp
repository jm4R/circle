#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/theme_follower.hpp>
#include <circle/controls/menu.hpp>
#include <circle/reactive/property.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>
#include <circle/theme.hpp>
#include <circle/timer.hpp>

#include <memory>
#include <string>

namespace circle::detail {

// Themed text control over an editor, like QML TextField over TextInput and
// TextArea over TextEdit: it adds the members both controls share, paints
// the background and placeholder, and styles the editor from the window
// theme. Instantiated for text_input and text_edit only.
template <typename Editor>
class CIRCLE_API text_control : public Editor
{
public: /*properties*/
    property<std::string> placeholder_text;
    property<circle::color> placeholder_text_color;
    property<bool> hover_enabled{true};
    // Tab focus sets active_focus_on_tab. Click focus takes focus on a press
    // also when active_focus_on_press is false.
    property<circle::focus_policy> focus_policy{
        circle::focus_policy::tab_focus};
    readonly_property<bool, text_control> hovered{false};
    const property_view<circle::focus_reason> focus_reason{this->focus_reason_};

public:
    bool is_mouse_target() const override;
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    bool takes_focus_on_press() const override;
    // The background's implicit size is its width and the theme's control
    // height. Vertical padding follows the theme's item spacing only when
    // requested; otherwise it stays zero.
    text_control(unit implicit_background_width, bool vertical_padding);

    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void on_theme_changed() override;
    bool is_hover_target() const override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void publish_implicit_size(unit content_width,
                               unit content_height) override;

    // Local area the background is painted in.
    virtual rect background_rectangle() const;

private:
    void apply_theme();
    void open_context_menu(point scene_position, bool select_word);
    void show_context_menu(point scene_position);
    void create_context_menu();
    void handle_press_and_hold(const pointer_event& pointer);

    ptr<menu> context_menu_;
    tracking_ptr<menu_item> cut_item_;
    tracking_ptr<menu_item> copy_item_;
    tracking_ptr<menu_item> paste_item_;
    tracking_ptr<menu_item> select_all_item_;
    std::unique_ptr<timer> press_and_hold_timer_;
    point press_and_hold_position_;
    unit implicit_background_width_;
    bool vertical_padding_;
    theme_follower<circle::color> themed_color_{this->color};
    theme_follower<circle::color> themed_selection_color_{
        this->selection_color};
    theme_follower<circle::color> themed_selected_text_color_{
        this->selected_text_color};
    theme_follower<circle::color> themed_placeholder_text_color_{
        placeholder_text_color};
    theme_follower<int> themed_pixel_size_{this->font.pixel_size};
    theme_follower<std::string> themed_font_family_{this->font.family};
    theme_follower<font_weight> themed_font_weight_{this->font.weight};
    theme_follower<unit> themed_left_padding_{this->left_padding};
    theme_follower<unit> themed_right_padding_{this->right_padding};
    theme_follower<unit> themed_top_padding_{this->top_padding};
    theme_follower<unit> themed_bottom_padding_{this->bottom_padding};
};

extern template class text_control<text_input>;
extern template class text_control<text_edit>;

} // namespace circle::detail
