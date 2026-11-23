#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/menu.hpp>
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
    const read_only_property<bool> hovered{hovered_};
    const read_only_property<circle::focus_reason> focus_reason{
        this->focus_reason_};

public:
    bool is_mouse_target() const override;
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    // The background's implicit size is its width and the theme's control
    // height. Vertical padding follows the theme's item spacing only when
    // requested; otherwise it stays zero.
    text_control(unit implicit_background_width, bool vertical_padding);

    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void on_theme_changed() override;
    void on_effective_enabled_changed() override;
    bool is_hover_target() const override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void publish_implicit_size(unit content_width,
                               unit content_height) override;

    // Local area the background is painted in.
    virtual rect background_rectangle() const;

    circle::theme resolved_theme() const;
    bool effectively_enabled() const;

private:
    void apply_theme();
    void open_context_menu(point scene_position, bool select_word);
    void show_context_menu(point scene_position);
    void create_context_menu();
    void handle_press_and_hold(const pointer_event& pointer);

    // Theme values last applied to styleable properties; a property still
    // holding its theme value follows the next theme, an assigned one stays.
    struct themed_defaults
    {
        circle::color color;
        circle::color selection_color;
        circle::color selected_text_color;
        circle::color placeholder_text_color;
        int pixel_size{-1};
        unit left_padding{};
        unit right_padding{};
        unit top_padding{};
        unit bottom_padding{};
    };

    property<bool> hovered_{false};
    tracking_ptr<menu> context_menu_;
    tracking_ptr<menu_item> cut_item_;
    tracking_ptr<menu_item> copy_item_;
    tracking_ptr<menu_item> paste_item_;
    tracking_ptr<menu_item> select_all_item_;
    std::unique_ptr<timer> press_and_hold_timer_;
    point press_and_hold_position_;
    unit implicit_background_width_;
    bool vertical_padding_;
    themed_defaults applied_theme_;
};

extern template class text_control<text_input>;
extern template class text_control<text_edit>;

} // namespace circle::detail
