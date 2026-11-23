#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/detail/connected_signal.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>
#include <string>
#include <utility>

namespace circle {

class button_group;
class timer;

// Qt::CheckState.
enum class check_state
{
    unchecked,
    partially_checked,
    checked
};

class CIRCLE_API abstract_button : public control
{
public: /*properties*/
    property<std::string> text;
    property<bool> checkable{false};
    property<bool> checked{false};
    // Checkable auto-exclusive buttons sharing a parent and no button_group
    // behave as one exclusive group.
    property<bool> auto_exclusive{false};
    // Like Qt: while held, clicked repeats every auto_repeat_interval ms after
    // auto_repeat_delay ms, instead of press_and_hold.
    property<bool> auto_repeat{false};
    property<int> auto_repeat_delay{300};
    property<int> auto_repeat_interval{100};

public: /*signals*/
    signal<> clicked;
    signal<> toggled;
    signal<> released;
    signal<> canceled;
    signal<> press_and_hold;
    // As in QML, connecting it makes the second press of a double click emit
    // double_clicked instead of a second clicked.
    detail::connected_signal<> double_clicked;

public:
    abstract_button();
    ~abstract_button() override;

    void describe_accessibility(
        accessible_description& description) const override;
    bool perform_accessibility_action(accessible_action action) override;
    std::uint32_t mnemonic_key() const override { return mnemonic_key_; }
    void activate_mnemonic() override;

protected:
    // The text without mnemonic markup, and the byte range of its mnemonic
    // character (start == end without one).
    const std::string& label_text() const { return label_text_; }
    std::pair<std::size_t, std::size_t> mnemonic_range() const
    {
        return {mnemonic_start_, mnemonic_end_};
    }
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    virtual bool next_check_state() const;
    // Applies one interactive check-state step; returns whether toggled is
    // emitted.
    virtual bool advance_check_state();
    // Keys that press and click the focused button: Space, as in Qt's
    // QPlatformTheme::ButtonPressKeys.
    virtual bool accepts_click_key(key_code key) const;
    void activate();

private:
    friend class button_group;
    friend class button_group_attached;
    void start_hold_timer();
    void stop_hold_timer();
    bool keeps_checked_on_click() const;
    void uncheck_auto_exclusive_siblings();
    void leave_button_group();
    ptr<timer> hold_timer_;
    tracking_ptr<button_group> group_;
    std::string label_text_;
    std::size_t mnemonic_start_{};
    std::size_t mnemonic_end_{};
    std::uint32_t mnemonic_key_{};
    bool held_{};
    bool double_click_{};
    bool pointer_down_{};
};

} // namespace circle
