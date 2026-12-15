#pragma once

#include <circle/export.hpp>
#include <circle/item.hpp>

namespace circle {

class CIRCLE_API stack_layout : public item
{
public:
    read_only_property<int, stack_layout> count{0};
    property<int> current_index{-1};

    stack_layout();

protected:
    void polish() override;

private:
    void update_pages();
    void select_page();

    std::vector<item_ptr> pages_;
    std::vector<scoped_connection> observations_;
    item_ptr selected_;
    bool automatic_index_{true};
    scoped_connection pages_changed_;
};

} // namespace circle
