#pragma once

#include <circle/button.hpp>
#include <circle/control.hpp>
#include <circle/text_field.hpp>

namespace circle {

class spin_box : public control
{
public: /*properties*/
    property<double> from{0.0};
    property<double> to{100.0};
    property<double> value{0.0};
    property<double> step_size{1.0};
    property<int> decimals{0};
    property<bool> editable{true};
    property<bool> wrap{false};

public: /*signals*/
    signal<double> value_modified;

public:
    spin_box();

    void increase();
    void decrease();
    tracking_ptr<text_field> editor() const { return editor_; }
    tracking_ptr<button> increase_button() const { return increase_button_; }
    tracking_ptr<button> decrease_button() const { return decrease_button_; }

protected:
    void on_event(const event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void set_user_value(double candidate);
    void normalize_value();
    void commit_editor();
    void update_text();
    void update_children();
    void relayout();

    ptr<text_field> editor_owner_;
    ptr<button> increase_owner_;
    ptr<button> decrease_owner_;
    tracking_ptr<text_field> editor_;
    tracking_ptr<button> increase_button_;
    tracking_ptr<button> decrease_button_;
    bool updating_{};
};

} // namespace circle
