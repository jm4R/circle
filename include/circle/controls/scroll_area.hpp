#pragma once

#include <circle/flickable.hpp>
#include <circle/controls/scroll_bar.hpp>

namespace circle {

class scroll_area : public item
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

public:
    scroll_area();

    tracking_ptr<flickable> flickable_item() const;
    tracking_ptr<scroll_bar> vertical_scroll_bar() const;
    tracking_ptr<scroll_bar> horizontal_scroll_bar() const;

    template <typename T>
    tracking_ptr<T> add_content()
    {
        return flickable_->add<T>();
    }

private:
    tracking_ptr<flickable> flickable_;
    tracking_ptr<scroll_bar> v_bar_;
    tracking_ptr<scroll_bar> h_bar_;
    bool syncing_{false};

    void sync_scroll_bars();
    void apply_bar_position_to_content();
};

} // namespace circle
