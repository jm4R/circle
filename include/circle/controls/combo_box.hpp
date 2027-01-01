#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/controls/popup.hpp>
#include <circle/list_model.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/validator.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace circle {

class combo_editor;
class combo_popup_target;

class CIRCLE_API combo_box : public control
{
public: /*properties*/
    // Texts of the rows; for rows with other data use set_model(). Assigning
    // it replaces a model set there.
    property<std::vector<std::string>> model;
    readonly_property<int, combo_box> count{0};
    property<int> current_index{-1};
    readonly_property<std::string, combo_box> current_text;
    readonly_property<int, combo_box> highlighted_index{-1};
    property<bool> popup_open{false};
    // Lets the user type. The text is completed from the rows; Return and
    // leaving the control select the row with this text, if there is one.
    property<bool> editable{false};
    // The text in the editor. It follows current_text when that changes.
    property<std::string> edit_text;
    // Observed, not owned, as in text_input.
    property<tracking_ptr<circle::validator>> validator;
    readonly_property<bool, combo_box> acceptable_input{true};
    property<bool> select_text_by_mouse{false};
    property<circle::input_method_hints> input_method_hints{
        circle::input_method_hints::none};

public: /*signals*/
    signal<int> activated;
    signal<int> highlighted;
    // Return was pressed in the editor of an editable box. A handler can add
    // a row for a new text, which then becomes current.
    signal<> accepted;

public:
    combo_box();
    ~combo_box() override;
    std::string text_at(int index) const;
    // Index of the first row with exactly this text, or -1.
    int find(const std::string& text) const;
    // Selects the text in the editor.
    void select_all();

    // Shows the rows of a list_model and follows its changes. As in QML, rows
    // inserted or removed do not move current_index. `text` is a function or
    // a member of the row that gives the shown text; text rows need none:
    // set_model(countries, &country::name).
    template <typename Model, typename Text = std::identity>
    void set_model(const Model& source, Text text = {})
    {
        using value_type =
            typename std::remove_cvref_t<decltype(*source)>::value_type;
        static_assert(
            std::is_convertible_v<
                std::invoke_result_t<Text&, const value_type&>, std::string>,
            "Pass a function or member that gives the text of a row");
        tracking_ptr<list_model<value_type>> rows = source;
        if (!rows)
        {
            set_model(nullptr);
            return;
        }
        std::vector<scoped_connection> connections;
        connections.push_back(
            rows.before_destroyed().connect([this] { set_model(nullptr); }));
        auto texts = [rows, text](int first, int count) mutable {
            std::vector<std::string> result;
            result.reserve(static_cast<std::size_t>(count));
            for (int index = first; index < first + count; ++index)
            {
                result.push_back(std::invoke(text, rows->at(index)));
            }
            return result;
        };
        connections.push_back(rows->rows_inserted.connect(
            [this, texts](int first, int count) mutable {
                replace_rows(first, 0, texts(first, count));
            }));
        connections.push_back(rows->rows_removed.connect(
            [this](int first, int count) { replace_rows(first, count, {}); }));
        connections.push_back(rows->data_changed.connect(
            [this, texts](int first, int last) mutable {
                const int count = last - first + 1;
                replace_rows(first, count, texts(first, count));
            }));
        connections.push_back(rows->rows_moved.connect(
            [this, texts](int from, int to, int count) mutable {
                const int first = std::min(from, to);
                const int changed = std::max(from, to) - first + count;
                replace_rows(first, changed, texts(first, changed));
            }));
        connections.push_back(
            rows->model_reset.connect([this, rows, texts]() mutable {
                replace_rows(0, *count, texts(0, rows->size()));
            }));
        install_model(std::move(connections), texts(0, rows->size()));
    }
    void set_model(std::nullptr_t);

    void describe_accessibility(
        accessible_description& description) const override;
    bool perform_accessibility_action(accessible_action action) override;

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    friend class combo_popup_target;
    friend class combo_popup_rows;
    friend class combo_editor;

    void install_model(std::vector<scoped_connection> connections,
                       std::vector<std::string> texts);
    // Changes the rows and keeps current_index, unless no row is left.
    void replace_rows(int first, int removed, std::vector<std::string> added);
    void select_first_row();
    void refresh_rows();
    void update_current_text();
    void show_editor(bool shown);
    void layout_editor();
    void user_edited(bool inserted);
    void accept_edit();
    void leave_editor();
    int find_ignoring_case(const std::string& text) const;
    float text_end() const;
    void update_baseline();
    void layout_popup();
    void toggle_popup();
    void select_item(int index);
    void move_to(int index);
    void set_highlight(int index, bool interactive);
    int next_item_starting_with(key_code key) const;
    void draw_popup_rows(gfx::context ctx);
    void collect_accessible_rows(std::vector<accessible_node>& nodes) const;
    int popup_index_at(float scene_x, float scene_y) const;

    scoped_connection popup_opened_changed_;
    ptr<popup> popup_target_;
    std::vector<std::string> texts_;
    std::vector<scoped_connection> model_connections_;
    bool installing_model_{};
    tracking_ptr<combo_editor> editor_;
    bool accepting_{};
    detail::theme_follower<unit> style_baseline_{baseline_offset};
};

} // namespace circle
