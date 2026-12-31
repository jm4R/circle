#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/controls/popup.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <string>
#include <vector>

namespace circle {

class combo_popup_target;

class CIRCLE_API combo_box : public control
{
public: /*properties*/
    property<std::vector<std::string>> model;
    readonly_property<int, combo_box> count{0};
    property<int> current_index{-1};
    readonly_property<std::string, combo_box> current_text;
    readonly_property<int, combo_box> highlighted_index{-1};
    property<bool> popup_open{false};

public: /*signals*/
    signal<int> activated;
    signal<int> highlighted;

public:
    combo_box();
    ~combo_box() override;
    std::string text_at(int index) const;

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

    void update_current_text();
    void update_baseline();
    void layout_popup();
    void toggle_popup();
    void select_item(int index);
    void move_to(int index);
    void set_highlight(int index, bool interactive);
    int next_item_starting_with(key_code key) const;
    void draw_popup_rows(gfx::context ctx);
    int popup_index_at(float scene_x, float scene_y) const;

    scoped_connection popup_opened_changed_;
    ptr<popup> popup_target_;
    detail::theme_follower<unit> style_baseline_{baseline_offset};
};

} // namespace circle
