#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/transition.hpp>

#include <memory>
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
    // Observed transitions (keep their owners alive), as QML pushEnter etc.
    // Exit transitions keep the outgoing page shown, and a popped page
    // attached, until they finish; busy is true meanwhile.
    property<tracking_ptr<transition>> push_enter;
    property<tracking_ptr<transition>> push_exit;
    property<tracking_ptr<transition>> pop_enter;
    property<tracking_ptr<transition>> pop_exit;
    property<tracking_ptr<transition>> replace_enter;
    property<tracking_ptr<transition>> replace_exit;

public:
    stack_view();
    explicit stack_view(ptr<circle::item> initial_item);
    ~stack_view() override;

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
    bool is_mouse_target() const override;

protected:
    void on_event(event& ev) override;
    void update_implicit_size() override;

private:
    struct running_transition
    {
        std::shared_ptr<transition_playback> playback;
        item_ptr page;
        // Completion must still identify this entry after page is destroyed.
        const circle::item* identity{};
        // Removed pages are released when their exit finishes; a replaced
        // page is owned here until then.
        bool removed{};
        ptr<circle::item> owned;
    };

    void attach_page(item_ptr page);
    // As in Qt, a page that left the stack keeps its size during its exit.
    void stop_following_size(item_ptr page);
    void release_page(item_ptr page);
    void publish_state();
    void activate_top(bool take_focus, const item_ptr& outgoing = {});
    void run_transition(const tracking_ptr<transition>& spec, item_ptr page,
                        bool exiting, bool removed,
                        ptr<circle::item> owned = {});
    void transition_finished(const circle::item* page);
    void finish_transitions();

    std::vector<ptr<circle::item>> pages_;
    std::vector<running_transition> running_;
    bool changing_{false};
};

} // namespace circle
