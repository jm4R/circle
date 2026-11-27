#pragma once

#include <circle/export.hpp>

#include <circle/controls/menu_item.hpp>
#include <circle/controls/popup.hpp>

#include <string>
#include <vector>

namespace circle {

class CIRCLE_API menu : public popup
{
public: /*properties*/
    // Shown by the menu_bar_item of a menu in a menu_bar.
    property<std::string> title;

public:
    menu();
    void describe_accessibility(
        accessible_description& description) const override;

    tracking_ptr<menu_item> add_item(std::string text);
    int count() const { return static_cast<int>(items_.size()); }
    tracking_ptr<menu_item> item_at(int index) const;

protected:
    void draw(gfx::context ctx) override;
    void on_theme_changed() override;

private:
    void relayout();
    void focus_next(int direction);

    std::vector<tracking_ptr<menu_item>> items_;
};

} // namespace circle
