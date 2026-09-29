#pragma once

#include <circle/text_input.hpp>
#include <circle/theme.hpp>

#include <string>

namespace circle {

// Themed single-line text control. Like QML TextField, it is a text_input
// and exposes the complete TextInput surface directly.
class text_field : public text_input
{
public: /*properties*/
    property<std::string> placeholder_text;
    property<circle::color> placeholder_text_color;
    property<bool> hover_enabled{true};
    const property<bool>& hovered{hovered_};

public:
    text_field();

    bool is_mouse_target() const override;

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void on_theme_changed() override;
    void cancel_pointer_state() override;

    void update_implicit_size() override;
    virtual unit implicit_background_width() const { return 180; }
    circle::theme resolved_theme() const;
    bool effectively_enabled() const;

private:
    void apply_theme();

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
    };

    property<bool> hovered_{false};
    bool pressed_{};
    themed_defaults applied_theme_;
};

} // namespace circle
