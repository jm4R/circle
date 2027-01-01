#pragma once

#include <circle/export.hpp>

#include <circle/controls/container.hpp>
#include <circle/controls/tab_button.hpp>

#include <map>
#include <string>

namespace circle {

class CIRCLE_API tab_bar : public container
{
public:
    enum position_t
    {
        header,
        footer
    };

public: /*properties*/
    property<unit> spacing{0};
    property<position_t> position{header};

public: /*signals*/
    signal<int> activated;

public:
    tab_bar();
    void describe_accessibility(
        accessible_description& description) const override;

    // Convenience helpers creating an owned tab_button / reading one back.
    tracking_ptr<tab_button> add_tab(std::string text);
    tracking_ptr<tab_button> tab_at(int index) const;
    bool is_mouse_target() const override { return false; }

protected:
    void update_implicit_size() override;
    void on_theme_changed() override;
    void content_added(item& content) override;
    void content_changed() override;

    property<unit> indicator_x_{0};

private:
    void synchronize_tabs();
    void relayout();
    void update_indicator();
    void update_motion();
    void move_current(int direction);

    tracking_ptr<item> indicator_;
    behavior<unit>* indicator_behavior_{};
    bool indicator_initialized_{};
    bool arranging_{};
    std::map<const item*, unit> assigned_widths_;
};

} // namespace circle
