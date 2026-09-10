#pragma once

#include <circle/menu_item.hpp>
#include <circle/popup.hpp>

#include <vector>

namespace circle {

class menu : public popup
{
public: /*signals*/
    signal<int> triggered;

public:
    menu();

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
