#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/item.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/timer.hpp>

#include <memory>
#include <string>
#include <vector>

namespace circle {

class text_edit : public item
{
public:
    enum echo_mode_t
    {
        normal_echo,
        password_echo
    };

public: /*properties*/
    circle::font font;
    property<circle::color> color;
    property<std::string> value;
    property<std::size_t> cursor_position{0};
    property<bool> read_only{false};
    property<echo_mode_t> echo_mode{normal_echo};
    property<std::string> password_character{"•"};

public: /*signals*/
    signal<> editing_finished;

public:
    explicit text_edit();

    bool is_mouse_target() const override;

    void select_all();
    void select_none();
    int select_start() const { return select_start_; }
    int select_end() const { return select_end_; }
    bool has_selection() const;
    std::string display_text() const;
    const std::string& preedit_text() const { return preedit_text_; }
    bool input_method_composing() const { return !preedit_text_.empty(); }
    rect input_method_cursor_rectangle() const;

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    std::optional<rect> input_method_area() const override;

private:
    void recalculate_size();
    void recalculate_caret();
    bool handle_key_press(key_event& ev);
    void insert_text(const std::string& text);
    void delete_selection();
    void set_preedit(const input_method_event& event);
    void clear_preedit();
    std::string display_preedit() const;

    // Horizontal preedit geometry in local coordinates.
    struct preedit_layout
    {
        float left{};
        float right{};
        float selection_left{};
        float selection_right{};
    };
    preedit_layout layout_preedit(float left) const;

    void cut();
    void copy();
    void paste();

    void push_undo();
    void undo();
    void redo();

    void move_cursor(int pos, bool extend_selection);
    void move_word_left(bool extend_selection);
    void move_word_right(bool extend_selection);

    std::string display_to(std::size_t source_bytes) const;
    float measure_to(std::size_t pos) const;
    void start_caret_blink();
    void stop_caret_blink();

private:
    struct undo_state
    {
        std::string text;
        int cursor;
        int sel_start;
        int sel_end;
    };

    unit text_width_{};
    unit text_height_{};
    unit caret_x_{};
    bool caret_dirty_{true};
    bool show_caret_{true};

    int select_start_{0};
    int select_end_{0};

    std::string preedit_text_;
    int preedit_selection_start_{};
    int preedit_selection_length_{};
    std::vector<undo_state> undo_stack_;
    std::vector<undo_state> redo_stack_;

    std::unique_ptr<timer> caret_timer_;
};

} // namespace circle
