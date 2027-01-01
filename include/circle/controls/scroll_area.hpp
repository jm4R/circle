#pragma once

#include <circle/export.hpp>

#include <circle/controls/scroll_bar.hpp>
#include <circle/flickable.hpp>

#include <cstddef>

namespace circle {

class CIRCLE_API scroll_area : public item
{
public: /*properties*/
    property<unit> content_width{0};
    property<unit> content_height{0};
    property<unit> content_x{0};
    property<unit> content_y{0};

    property<scroll_bar::policy_t> horizontal_scroll_bar_policy{
        scroll_bar::as_needed};
    property<scroll_bar::policy_t> vertical_scroll_bar_policy{
        scroll_bar::as_needed};
    // As in ScrollView, the area takes every wheel event over it, also at
    // the end of its content; when false, the wheel neither scrolls it nor
    // stops at it.
    property<bool> wheel_enabled{true};

public:
    scroll_area();

    tracking_ptr<flickable> flickable_item() const;
    tracking_ptr<scroll_bar> vertical_scroll_bar() const;
    tracking_ptr<scroll_bar> horizontal_scroll_bar() const;

    // Children belong to flickable_item(), which scrolls them. A text_area is
    // attached to the area the way QML ScrollView attaches a TextArea.
    item& child_host() override { return *flickable_; }
    void insert(item_ptr child, std::size_t index) override;
    void insert_after(const item_ptr& sibling, item_ptr child) override;

protected:
    void own_child(ptr<item> child) override;
    void on_event(event& ev) override;

private:
    tracking_ptr<flickable> flickable_;
    tracking_ptr<scroll_bar> v_bar_;
    tracking_ptr<scroll_bar> h_bar_;
    bool syncing_{false};

    void adopt_content(const item_ptr& content);
    void sync_scroll_bars();
    void update_bar_corner();
    void apply_bar_position_to_content();
};

} // namespace circle
