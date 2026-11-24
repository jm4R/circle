#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/detail/text_editor.hpp>

#include <memory>
#include <string>

namespace circle {

// Multi-line editable plain text, modeled on QML TextEdit without rich text:
// the content is always plain text, so there is no text_format. The members
// it shares with QML TextInput live in detail::text_editor.
class CIRCLE_API text_edit : public detail::text_editor
{
public:
    enum wrap_mode_t
    {
        no_wrap,
        word_wrap,
        wrap_anywhere,
        wrap
    };

public: /*properties*/
    property<wrap_mode_t> wrap_mode{no_wrap};
    property<unit> tab_stop_distance{80};
    // Follows !read_only until assigned, as in QML; when false, navigation
    // keys neither move the caret nor are accepted.
    property<bool> select_by_keyboard{true};

    const read_only_property<int> line_count{line_count_};

public:
    explicit text_edit();
    ~text_edit() override;

    void describe_accessibility(
        accessible_description& description) const override;

    // Appends a new paragraph, separated by a line break unless the text is
    // empty.
    void append(const std::string& value);

protected:
    void draw(gfx::context ctx) override;

    void invalidate_layout() override;
    void relayout() override;
    circle::input_method_hints effective_input_method_hints() const override;
    rect caret_rectangle() const override;
    rect byte_rectangle(std::size_t byte) const override;
    std::size_t byte_at(float x, float y) const override;
    std::string normalize_assigned_text(std::string value) const override;
    std::string prepare_insertion(std::string value,
                                  std::size_t replaced_bytes) const override;
    std::size_t cursor_after_assignment() const override;
    bool keyboard_selection_enabled() const override;
    void select_block_at(std::size_t byte) override;
    bool handle_key_press(key_event& ev) override;
    // Height Page Up/Down move by; controls in a scrolling view use the
    // viewport instead of the whole content.
    virtual float visible_height() const;

private:
    struct layout_state;

    std::size_t display_offset(std::size_t byte) const;
    std::size_t source_offset(std::size_t display) const;
    rect display_rectangle(std::size_t display) const;
    float line_left(std::size_t line) const;
    float line_top(std::size_t line) const;
    float line_height() const;
    void move_vertically(int lines, bool extend_selection);

    property<int> line_count_{1};
    std::unique_ptr<layout_state> layout_;
    bool explicit_select_by_keyboard_{};
    bool deriving_select_by_keyboard_{};
    // Horizontal target kept while the cursor moves across lines.
    float preferred_x_{};
    std::size_t preferred_x_cursor_{};
    bool has_preferred_x_{};
};

} // namespace circle
