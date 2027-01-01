#pragma once

#include <circle/export.hpp>
#include <circle/timer.hpp>

#include <circle/controls/button.hpp>
#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/timer.hpp>

namespace circle::detail {

class CIRCLE_API spin_box_control : public control
{
public: /*properties*/
    property<bool> editable{false};
    property<bool> wrap{false};

public: /*signals*/
    signal<> value_modified;

public:
    void increase();
    void decrease();
    tracking_ptr<text_field> editor() const { return editor_; }
    tracking_ptr<button> increase_button() const { return increase_button_; }
    tracking_ptr<button> decrease_button() const { return decrease_button_; }

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    spin_box_control();
    bool perform_accessibility_action(accessible_action action) override;

    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

    virtual void step(bool increase, bool user_initiated) = 0;
    virtual void commit_editor() = 0;
    virtual void refresh_children() = 0;
    void update_step_controls(bool can_decrease, bool can_increase);

private:
    void relayout();
    void start_press_repeat(bool increase);

    tracking_ptr<text_field> editor_;
    tracking_ptr<button> increase_button_;
    tracking_ptr<button> decrease_button_;
    ptr<timer> press_repeat_;
    theme_follower<unit> style_baseline_{baseline_offset};
    bool press_repeated_{};
    std::vector<scoped_connection> part_connections_;
};

} // namespace circle::detail
