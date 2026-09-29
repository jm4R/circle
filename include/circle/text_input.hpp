#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/timer.hpp>

#include <memory>
#include <string>
#include <vector>

namespace circle {

// Single-line editable plain text, modeled on QML TextInput. Text positions
// (cursor_position, selection bounds, length and the position arguments of
// the editing methods) count UTF-16 code units, exactly like QML.
class text_input : public item
{
public:
    enum echo_mode_t
    {
        normal,
        no_echo,
        password,
        password_echo_on_edit
    };

    enum h_alignment_t
    {
        align_left,
        align_right,
        align_hcenter
    };

    enum v_alignment_t
    {
        align_top,
        align_bottom,
        align_vcenter
    };

    enum selection_mode_t
    {
        select_characters,
        select_words
    };

public: /*properties*/
    circle::font font;
    property<circle::color> color{circle::color{0x000000}};
    property<circle::color> selection_color{circle::color{0x308cc6}};
    property<circle::color> selected_text_color{circle::color{0xffffff}};
    property<std::string> text;
    property<int> cursor_position{0};
    property<bool> cursor_visible{false};
    property<bool> read_only{false};
    property<echo_mode_t> echo_mode{normal};
    property<std::string> password_character{"•"};
    property<int> maximum_length{32767};
    property<h_alignment_t> horizontal_alignment{align_left};
    property<v_alignment_t> vertical_alignment{align_top};
    property<bool> auto_scroll{true};
    property<bool> select_by_mouse{true};
    property<selection_mode_t> mouse_selection_mode{select_characters};
    property<bool> persistent_selection{false};
    property<bool> active_focus_on_press{true};
    property<unit> padding{0};
    property<unit> top_padding{0};
    property<unit> left_padding{0};
    property<unit> right_padding{0};
    property<unit> bottom_padding{0};

    const property<int>& length{length_};
    const property<std::string>& display_text{display_text_};
    const property<int>& selection_start{selection_start_};
    const property<int>& selection_end{selection_end_};
    const property<std::string>& selected_text{selected_text_};
    const property<rect>& cursor_rectangle{cursor_rectangle_};
    const property<unit>& content_width{content_width_};
    const property<unit>& content_height{content_height_};
    const property<bool>& can_undo{can_undo_};
    const property<bool>& can_redo{can_redo_};
    // Refreshed when the input gains focus and after its own clipboard
    // writes; Circle has no clipboard change notification.
    const property<bool>& can_paste{can_paste_};
    const property<bool>& input_method_composing{input_method_composing_};
    const property<std::string>& preedit_text{preedit_text_};

public: /*signals*/
    signal<> accepted;
    signal<> editing_finished;
    signal<> text_edited;

public:
    explicit text_input();

    bool is_mouse_target() const override;

    void clear();
    void copy();
    void cut();
    void paste();
    void undo();
    void redo();
    void deselect();
    void select(int start, int end);
    void select_all();
    void select_word();
    std::string get_text(int start, int end) const;
    void insert(int position, const std::string& value);
    void remove(int start, int end);
    void move_cursor_selection(int position,
                               selection_mode_t mode = select_characters);
    void ensure_visible(int position);
    int position_at(float x, float y) const;
    rect position_to_rectangle(int position) const;

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    std::optional<rect> input_method_area() const override;

    // Publishes implicit_width/implicit_height after the content is
    // measured; controls override it to add their background size.
    virtual void update_implicit_size();

private:
    struct undo_state
    {
        std::string text;
        std::size_t cursor;
        std::size_t anchor;
    };

    // Horizontal preedit geometry relative to the start of the text line.
    struct preedit_layout
    {
        float left{};
        float right{};
        float selection_left{};
        float selection_right{};
    };

    void on_text_changed();
    void on_focus_changed(bool focused);
    void handle_pointer_event(pointer_event& ev);
    bool handle_key_press(key_event& ev);
    void handle_text_input(const std::string& value);

    void replace_bytes(std::size_t start, std::size_t end,
                       const std::string& value);
    void set_cursor_bytes(std::size_t cursor, std::size_t anchor);
    void move_cursor(std::size_t cursor, bool extend_selection);
    void remove_selection();
    std::string limit_to_maximum_length(const std::string& value,
                                        std::size_t replaced_bytes) const;

    std::size_t selection_low() const { return std::min(cursor_, anchor_); }
    std::size_t selection_high() const { return std::max(cursor_, anchor_); }
    bool has_selection() const { return cursor_ != anchor_; }
    std::size_t to_bytes(int position) const;
    int to_position(std::size_t bytes) const;
    std::size_t word_start(std::size_t bytes) const;
    std::size_t word_end(std::size_t bytes) const;
    std::size_t previous_word(std::size_t bytes) const;
    std::size_t next_word(std::size_t bytes) const;
    std::size_t byte_at(float local_x) const;

    void push_undo();
    void clear_history();

    void set_preedit(const input_method_event& event);
    void clear_preedit();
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

    void update_layout();
    void update_scroll();
    void sync_state();
    void refresh_can_paste();
    void start_caret_blink();
    void stop_caret_blink();

    property<int> length_{0};
    property<std::string> display_text_;
    property<int> selection_start_{0};
    property<int> selection_end_{0};
    property<std::string> selected_text_;
    property<rect> cursor_rectangle_;
    property<unit> content_width_{0};
    property<unit> content_height_{0};
    property<bool> can_undo_{false};
    property<bool> can_redo_{false};
    property<bool> can_paste_{false};
    property<bool> input_method_composing_{false};
    property<std::string> preedit_text_;

    std::size_t cursor_{0};
    std::size_t anchor_{0};
    float scroll_{0};
    bool show_caret_{true};
    bool changing_text_{false};
    bool syncing_state_{false};
    bool password_echo_editing_{false};

    bool selecting_with_mouse_{false};
    selection_mode_t drag_mode_{select_characters};
    std::size_t drag_origin_start_{0};
    std::size_t drag_origin_end_{0};

    int preedit_selection_start_{};
    int preedit_selection_length_{};
    std::vector<undo_state> undo_stack_;
    std::vector<undo_state> redo_stack_;

    std::unique_ptr<timer> caret_timer_;
};

} // namespace circle
