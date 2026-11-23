#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

#include <string>
#include <vector>

namespace circle {

class combo_popup_target;

class CIRCLE_API combo_box : public control
{
private:
    property<std::string> current_text_;

public: /*properties*/
    property<std::vector<std::string>> model;
    property<int> current_index{-1};
    const read_only_property<std::string> current_text{current_text_};
    property<bool> popup_open{false};

public: /*signals*/
    signal<int> activated;

public:
    combo_box();
    ~combo_box() override;

    void describe_accessibility(
        accessible_description& description) const override;
    bool perform_accessibility_action(accessible_action action) override;

    int count() const { return static_cast<int>(model->size()); }

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    friend class combo_popup_target;

    void repair_index();
    void update_current_text();
    void layout_popup();
    void toggle_popup();
    void select_item(int index);
    void move_to(int index);
    int next_item_starting_with(key_code key) const;
    void draw_popup(gfx::context ctx);
    int popup_index_at(float device_x, float device_y) const;

    ptr<combo_popup_target> popup_owner_;
    tracking_ptr<item> popup_target_;
    int highlighted_index_{-1};
    bool repairing_{};
};

} // namespace circle
