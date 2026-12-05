#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/detail/text_editor.hpp>
#include <circle/validator.hpp>

#include <memory>
#include <string>
#include <vector>

namespace circle {

namespace detail {
class input_mask;
struct shaped_line;
} // namespace detail

// Single-line editable plain text, modeled on QML TextInput. The members it
// shares with QML TextEdit live in detail::text_editor.
class CIRCLE_API text_input : public detail::text_editor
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
    // Observed, not owned; edits producing invalid text are rejected.
    property<tracking_ptr<circle::validator>> validator;
    // QML input mask syntax. Unlike Qt, `text` keeps the full masked string
    // including literals and blank characters.
    property<std::string> input_mask;

    const read_only_property<std::string> display_text{display_text_};
    const read_only_property<bool> acceptable_input{acceptable_input_};

public: /*signals*/
    signal<> accepted;
    signal<> text_edited;

public:
    explicit text_input();
    ~text_input() override;

    void describe_accessibility(
        accessible_description& description) const override;

    void ensure_visible(int position);

protected:
    void draw(gfx::context ctx) override;

    void relayout() override;
    rect caret_rectangle() const override;
    rect byte_rectangle(std::size_t byte) const override;
    std::size_t byte_at(float x, float y) const override;
    std::string normalize_assigned_text(std::string value) const override;
    std::size_t cursor_after_assignment() const override;
    std::string prepare_insertion(std::string value,
                                  std::size_t replaced_bytes) const override;
    bool reveals_text() const override;
    circle::input_method_hints effective_input_method_hints() const override;
    void before_user_insertion() override;
    void after_user_edit() override;
    void on_focus_lost() override;
    bool accepts_edit(std::size_t start, std::size_t end,
                      const std::string& inserted, std::string& candidate,
                      std::size_t& cursor) const override;
    bool finishes_editing() override;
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
    // Caret x of a byte offset of the committed display text (no preedit).
    float measure_to(std::size_t source_bytes) const;
    // Caret x of a byte offset of the display text including the preedit.
    float composed_caret(std::size_t display_bytes) const;
    void reshape();
    float line_height() const;
    // Width minus horizontal padding, never negative.
    float text_area_width() const;
    float text_left() const;
    float text_top() const;
    void update_scroll();
    validator::state_t validation_state(std::string& candidate,
                                        int& position) const;
    void update_acceptable_input();
    // Applies the validator's fixup when the text is not yet acceptable.
    bool make_acceptable();

    property<std::string> display_text_;
    property<bool> acceptable_input_{true};
    scoped_connection validator_changed_;
    std::unique_ptr<detail::input_mask> mask_;
    struct shaped_display;
    std::unique_ptr<shaped_display> committed_;
    std::unique_ptr<shaped_display> composed_;
    // Grapheme cluster starts of `text` and the text they were found in.
    mutable std::string grapheme_source_;
    mutable std::vector<std::size_t> graphemes_;
    const std::vector<std::size_t>& source_graphemes() const;
    float scroll_{0};
    bool password_echo_editing_{false};
};

} // namespace circle
