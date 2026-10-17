#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

#include <type_traits>
#include <utility>
#include <vector>

namespace circle {

class CIRCLE_API stack_view : public control
{
private:
    property<bool> busy_{false};
    property<item_ptr> current_item_;
    property<int> depth_{0};
    property<bool> empty_{true};

public: /*properties*/
    const read_only_property<bool> busy{busy_};
    const read_only_property<item_ptr> current_item{current_item_};
    const read_only_property<int> depth{depth_};
    const read_only_property<bool> empty{empty_};

public:
    stack_view();
    explicit stack_view(ptr<circle::item> initial_item);

    item_ptr push(ptr<circle::item> page);

    template <typename Page, typename... Args>
    tracking_ptr<Page> push(Args&&... args)
    {
        static_assert(std::is_base_of_v<circle::item, Page>,
                      "StackView pages must derive from item");
        auto page = make_ptr<Page>(std::forward<Args>(args)...);
        tracking_ptr<Page> result{page};
        push(std::move(page));
        return result;
    }

    ptr<circle::item> pop();
    item_ptr replace(ptr<circle::item> page);
    void clear();

    item_ptr get(int index) const;
    bool is_mouse_target() const override { return false; }

private:
    void attach_page(item_ptr page);
    void release_page(item_ptr page);
    void publish_state();
    void activate_top(bool take_focus);

    std::vector<ptr<circle::item>> pages_;
    bool changing_{false};
};

} // namespace circle
