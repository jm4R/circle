#pragma once

#include <circle/detail/text_editor.hpp>

#include <string>

namespace circle {

// Single-line editable plain text, modeled on QML TextInput. The members it
// shares with QML TextEdit live in detail::text_editor.
class text_input : public detail::text_editor
{
public:
    enum echo_mode_t
    {
        normal,
        no_echo,
        password,
        password_echo_on_edit
    };

public: /*properties*/
    property<echo_mode_t> echo_mode{normal};
    property<std::string> password_character{"•"};
    property<int> maximum_length{32767};
    property<bool> auto_scroll{true};

    const property<std::string>& display_text{display_text_};

public: /*signals*/
    signal<> accepted;
    signal<> text_edited;

public:
    explicit text_input();

    void ensure_visible(int position);

protected:
    void draw(gfx::context ctx) override;

    // Publishes implicit_width/implicit_height after the content is
    // measured; controls override it to add their background size.
    virtual void update_implicit_size();

    void relayout() override;
    rect caret_rectangle() const override;
    rect byte_rectangle(std::size_t byte) const override;
    std::size_t byte_at(float x, float y) const override;
    std::string normalize_assigned_text(std::string value) const override;
    std::string prepare_insertion(std::string value,
                                  std::size_t replaced_bytes) const override;
    bool reveals_text() const override;
    void before_user_insertion() override;
    void after_user_edit() override;
    void on_focus_lost() override;
    bool handle_key_press(key_event& ev) override;

private:
    // Horizontal preedit geometry relative to the start of the text line.
    struct preedit_layout
    {
        float left{};
        float right{};
        float selection_left{};
        float selection_right{};
    };

    bool masks_text() const;
    std::string mask_character() const;
    std::string display_to(std::size_t source_bytes) const;
    std::string display_with_preedit() const;
    preedit_layout layout_preedit(float left) const;
    float measure_display(const std::string& value) const;
    float measure_to(std::size_t source_bytes) const;
    float line_height() const;
    float text_left() const;
    float text_top() const;
    void update_scroll();

    property<std::string> display_text_;
    float scroll_{0};
    bool password_echo_editing_{false};
};

} // namespace circle
