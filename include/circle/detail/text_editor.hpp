#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/timer.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace circle::detail {

// Editing model shared by text_input (QML TextInput) and text_edit (QML
// TextEdit): the members both QML types have, their selection, undo,
// clipboard, input-method and pointer behavior. Text positions count UTF-16
// code units like QML; the text itself stays UTF-8. Derived items provide
// the geometry and painting.
class CIRCLE_API text_editor : public item
{
public:
    // The names hide circle::alignment_flag in derived components, so the
    // values match it, as in Qt, and also work as layout hints.
    enum h_alignment_t : std::uint32_t
    {
        align_left = circle::align_left,
        align_right = circle::align_right,
        align_hcenter = circle::align_hcenter
    };
    enum v_alignment_t : std::uint32_t
    {
        align_top = circle::align_top,
        align_bottom = circle::align_bottom,
        align_vcenter = circle::align_vcenter
    };
    friend constexpr std::uint32_t operator|(h_alignment_t lhs,
                                             v_alignment_t rhs)
    {
        return static_cast<std::uint32_t>(lhs) |
               static_cast<std::uint32_t>(rhs);
    }
    friend constexpr std::uint32_t operator|(v_alignment_t lhs,
                                             h_alignment_t rhs)
    {
        return rhs | lhs;
    }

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
    property<h_alignment_t> horizontal_alignment{align_left};
    // Turns align_left into align_right for right-to-left text;
    // effective_horizontal_alignment reports the result.
    property<bool> align_by_text_direction{true};
    property<v_alignment_t> vertical_alignment{align_top};
    property<bool> select_by_mouse{true};
    property<selection_mode_t> mouse_selection_mode{select_characters};
    property<bool> persistent_selection{false};
    property<bool> active_focus_on_press{true};
    property<circle::input_method_hints> input_method_hints{
        circle::input_method_hints::none};
    property<unit> padding{0};
    property<unit> top_padding{0};
    property<unit> left_padding{0};
    property<unit> right_padding{0};
    property<unit> bottom_padding{0};

    readonly_property<int, text_editor> length{0};
    readonly_property<int, text_editor> selection_start{0};
    readonly_property<int, text_editor> selection_end{0};
    readonly_property<std::string, text_editor> selected_text;
    readonly_property<rect, text_editor> cursor_rectangle;
    readonly_property<unit, text_editor> content_width{0};
    readonly_property<unit, text_editor> content_height{0};
    readonly_property<bool, text_editor> can_undo{false};
    readonly_property<bool, text_editor> can_redo{false};
    // Refreshed when the editor gains focus and after its own clipboard
    // writes; Circle has no clipboard change notification.
    readonly_property<bool, text_editor> can_paste{false};
    readonly_property<bool, text_editor> input_method_composing{false};
    readonly_property<std::string, text_editor> preedit_text;
    readonly_property<h_alignment_t, text_editor>
        effective_horizontal_alignment{align_left};

public: /*signals*/
    signal<> editing_finished;

public:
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
    int position_at(float x, float y) const;
    rect position_to_rectangle(int position) const;

protected:
    text_editor();

    void on_event(event& ev) override;
    std::optional<rect> input_method_area() const override;
    std::optional<input_method_state> input_method_query() const override;

    // Geometry of the derived item. relayout() measures the content and
    // publishes content and implicit sizes; the rectangles are local.
    virtual void invalidate_layout() {}
    virtual void relayout() = 0;
    // Receives the measured content size including padding; controls
    // override it to account for their background.
    virtual void publish_implicit_size(unit content_width, unit content_height);
    virtual rect caret_rectangle() const = 0;
    virtual rect byte_rectangle(std::size_t byte) const = 0;
    virtual std::size_t byte_at(float x, float y) const = 0;

    // Text policy of the derived QML type.
    virtual std::string normalize_assigned_text(std::string value) const;
    virtual std::string prepare_insertion(std::string value,
                                          std::size_t replaced_bytes) const;
    virtual std::size_t cursor_after_assignment() const;
    virtual bool reveals_text() const { return true; }
    virtual circle::input_method_hints effective_input_method_hints() const;
    virtual bool keyboard_selection_enabled() const { return true; }
    virtual void select_block_at(std::size_t byte);
    virtual void before_user_insertion() {}
    virtual void after_user_edit() {}
    virtual void on_focus_lost() {}
    // Validates replacing bytes [start, end) by `inserted`, whose plain
    // result is `candidate`; may rewrite the candidate and the caret byte.
    // Returning false rejects the edit. Assigning `text` bypasses it.
    virtual bool accepts_edit(std::size_t /*start*/, std::size_t /*end*/,
                              const std::string& /*inserted*/,
                              std::string& /*candidate*/,
                              std::size_t& /*cursor*/) const
    {
        return true;
    }
    // Whether losing focus reports editing_finished.
    virtual bool finishes_editing() { return true; }

    // Handles keys common to both editors; returns whether it is accepted.
    virtual bool handle_key_press(key_event& ev);
    bool overrides_shortcut(const key_event& ev) const override;

    // Layout, cursor rectangle, observable state and repaint, in that order.
    void refresh();
    void restart_text_input();
    void take_focus_from_press();
    virtual bool takes_focus_on_press() const { return *active_focus_on_press; }
    void paste_text(const std::string& value);
    void read_clipboard(void (text_editor::*insert)(const std::string&));
    void paste_user_text(const std::string& value);
    // Cursor rectangle and repaint only, for scrolling without relayout.
    void refresh_cursor();
    void insert_user_text(const std::string& value);

    const std::string& current_text() const { return *text; }
    std::size_t cursor_byte() const { return cursor_; }
    std::size_t selection_low() const { return std::min(cursor_, anchor_); }
    std::size_t selection_high() const { return std::max(cursor_, anchor_); }
    bool has_selection() const { return cursor_ != anchor_; }
    // Byte offset of the input-method caret inside the preedit text.
    std::size_t preedit_caret_bytes() const;
    // Byte range of the selected part of the preedit text.
    std::pair<std::size_t, std::size_t> preedit_selection_bytes() const;
    bool caret_painted() const;

    void set_cursor_bytes(std::size_t cursor, std::size_t anchor);
    void move_cursor(std::size_t cursor, bool extend_selection);
    std::size_t to_bytes(int position) const;
    int to_position(std::size_t bytes) const;
    std::size_t word_start(std::size_t bytes) const;
    std::size_t word_end(std::size_t bytes) const;
    std::size_t previous_word(std::size_t bytes) const;
    std::size_t next_word(std::size_t bytes) const;

    bool selection_held_by_popup_{false};
    bool focus_on_touch_release_{false};
    bool separate_undo_on_move_{false};

private:
    // One edit as the replaced byte range, so history does not copy the
    // whole text.
    struct undo_step
    {
        std::size_t start;
        std::string removed;
        std::string inserted;
        std::size_t cursor_before;
        std::size_t anchor_before;
        std::size_t cursor_after;
        std::size_t anchor_after;
    };

    void on_text_changed();
    void on_focus_changed(bool focused);
    void handle_pointer_event(pointer_event& ev);
    void handle_text_input(const std::string& value);
    void replace_around_cursor(int start, int length);

    void assign_text(std::string value, std::size_t cursor, std::size_t anchor);
    // Records an undoable replacement of [start, end); without a cursor the
    // caret follows the inserted text.
    void edit_bytes(std::size_t start, std::size_t end,
                    const std::string& value);
    void edit_bytes(std::size_t start, std::size_t end,
                    const std::string& value, std::size_t cursor,
                    std::size_t anchor);
    void remove_selection();
    // Pushes an undo step, merging runs of typing or deleting like Qt.
    void record_undo(undo_step step);
    void ensure_utf16_index() const;

    void set_preedit(const input_method_event& event);
    void clear_preedit();
    void sync_state();
    void refresh_can_paste();
    void start_caret_blink();
    void stop_caret_blink();

protected:
    void set_content_width(unit value) { content_width.set(value); }
    void set_content_height(unit value) { content_height.set(value); }

    // Alignment of a paragraph with the given direction.
    h_alignment_t alignment_for(bool right_to_left) const;

private:
    std::size_t cursor_{0};
    std::size_t anchor_{0};
    bool show_caret_{true};
    bool changing_text_{false};
    bool syncing_state_{false};
    bool undo_separator_pending_{false};

    bool selecting_with_mouse_{false};
    selection_mode_t drag_mode_{select_characters};
    std::size_t drag_origin_start_{0};
    std::size_t drag_origin_end_{0};

    int preedit_selection_start_{};
    int preedit_selection_length_{};
    std::vector<undo_step> undo_stack_;
    std::vector<undo_step> redo_stack_;

    // UTF-16 units before every 4 KiB block of the text, rebuilt lazily after
    // a change, so positions are found without scanning the whole text.
    mutable std::vector<int> utf16_blocks_;
    mutable int utf16_length_{};
    mutable bool utf16_index_valid_{false};

    std::unique_ptr<timer> caret_timer_;
    void update_effective_alignment();
};

} // namespace circle::detail
