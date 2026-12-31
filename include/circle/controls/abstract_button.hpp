#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/detail/connected_signal.hpp>
#include <circle/icon.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace circle {

namespace detail {
class icon_image;
} // namespace detail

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
public:
    enum display_t
    {
        icon_only,
        text_only,
        text_beside_icon,
        text_under_icon
    };

public: /*properties*/
    property<std::string> text;
    // Shown by button, menu_item and tab_button; like Qt's Basic style,
    // check_box, radio_button and switch_control ignore it.
    circle::icon icon;
    property<display_t> display{text_beside_icon};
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

    // Flips `checked` without emitting toggled, also on a button that is not
    // checkable, and keeps a binding on `checked`.
    void toggle();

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
    void on_theme_changed() override;

    // The Basic style's IconLabel content: the icon, fitted within
    // icon.width x icon.height, and the label text arranged by display and
    // separated by the theme's item_spacing.
    circle::size icon_label_implicit_size() const;
    // Draws the content inside area, centred or starting at its left edge.
    // The icon is tinted with icon.color, or with ink while icon.color
    // follows default_icon_color().
    void draw_icon_label(gfx::context ctx, circle::rect area, circle::color ink,
                         bool align_left = false) const;
    // The style's icon.color for the current state (its text colour), which
    // icon.color follows until assigned. Transparent, as in AbstractButton,
    // unless a style overrides it; call update_icon_color() when the state
    // it depends on changes.
    virtual circle::color default_icon_color() const;
    void update_icon_color();
    virtual unit label_baseline() const;
    // Baseline of draw_icon_label() in an area of this vertical extent.
    unit icon_label_baseline(unit y, unit height) const;
    virtual bool next_check_state() const;
    // Whether a button pressed with the pointer stays pressed, and clicks, when
    // the pointer leaves it.
    virtual bool keeps_pressed_outside() const { return false; }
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
    void update_baseline();
    // Returns false when a handler destroyed the button.
    bool step_check_state();
    void finish_click(bool clicks);
    void start_hold_timer();
    void stop_hold_timer();
    bool keeps_checked_on_click() const;
    void uncheck_auto_exclusive_siblings();
    void leave_button_group();
    struct icon_label_parts
    {
        bool show_icon{};
        bool show_text{};
        circle::size icon_extent;
        circle::size text_extent;
        unit spacing{};
    };
    circle::size icon_size() const;
    icon_label_parts icon_label_layout() const;
    ptr<timer> hold_timer_;
    std::unique_ptr<detail::icon_image> icon_image_;
    tracking_ptr<button_group> group_;
    std::string label_text_;
    detail::theme_follower<unit> style_baseline_{baseline_offset};
    std::size_t mnemonic_start_{};
    std::size_t mnemonic_end_{};
    std::uint32_t mnemonic_key_{};
    bool held_{};
    bool double_click_{};
    bool pointer_down_{};
    bool icon_color_follows_style_{true};
    bool applying_icon_color_{};
};

} // namespace circle
