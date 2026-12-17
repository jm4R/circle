#include <circle/controls/stack_view.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace circle {
namespace {

class mutation_guard
{
public:
    explicit mutation_guard(bool& changing) : changing_{changing}
    {
        changing_ = true;
    }

    ~mutation_guard() { changing_ = false; }

private:
    bool& changing_;
};

} // namespace

stack_view::stack_view()
{
    cursor = "default";
    update_implicit_size();
    busy.value_changed() += [this](bool transitioning) {
        set_blocks_child_pointer_input(transitioning);
    };
}

stack_view::stack_view(ptr<circle::item> initial_item) : stack_view()
{
    push(std::move(initial_item));
}

stack_view::~stack_view()
{
    for (auto& entry : running_)
    {
        if (entry.playback)
        {
            entry.playback->stop();
        }
    }
}

void stack_view::run_transition(const tracking_ptr<transition>& spec,
                                item_ptr page, bool exiting, bool removed,
                                ptr<circle::item> owned)
{
    if (!page)
    {
        return;
    }
    const auto* identity = page.get();
    const bool animated = spec && *spec->enabled && scene();
    if (!animated)
    {
        if (exiting)
        {
            running_.push_back(
                {nullptr, page, identity, removed, std::move(owned)});
            transition_finished(identity);
        }
        return;
    }
    if (exiting)
    {
        page->visible = true;
    }
    running_.push_back(
        {nullptr, page, identity, removed && exiting, std::move(owned)});
    busy.set(true);
    auto playback = spec->run(*page, [self = item::tracking_from(this),
                                      identity]() mutable {
        if (self)
        {
            static_cast<stack_view*>(self.get())->transition_finished(identity);
        }
    });
    for (auto& entry : running_)
    {
        if (entry.identity == identity && !entry.playback)
        {
            entry.playback = std::move(playback);
            break;
        }
    }
}

void stack_view::transition_finished(const circle::item* page)
{
    const auto found = std::find_if(running_.begin(), running_.end(),
                                    [page](const running_transition& entry) {
                                        return entry.identity == page;
                                    });
    if (found == running_.end())
    {
        return;
    }
    auto entry = std::move(*found);
    running_.erase(found);
    if (entry.page)
    {
        const bool current = entry.page.get() == current_item->get();
        if (entry.removed)
        {
            if (entry.page->parent() == this)
            {
                release_page(entry.page);
            }
        }
        else if (!current)
        {
            entry.page->visible = false;
        }
    }
    busy.set(!running_.empty());
}

void stack_view::finish_transitions()
{
    while (!running_.empty())
    {
        auto playback = running_.front().playback;
        const auto* page = running_.front().identity;
        if (playback)
        {
            playback->stop();
        }
        transition_finished(page);
    }
}

item_ptr stack_view::push(ptr<circle::item> page)
{
    if (changing_ || !page)
    {
        return {};
    }

    finish_transitions();
    mutation_guard guard{changing_};
    item_ptr result{page};
    item_ptr outgoing = *current_item;
    const bool take_focus = outgoing && outgoing->focus;
    const auto exit = *push_exit;
    const bool keep_outgoing_visible = exit && *exit->enabled && scene();

    pages_.push_back(std::move(page));
    attach_page(result);
    activate_top(take_focus, keep_outgoing_visible ? outgoing : item_ptr{});
    publish_state();
    if (outgoing)
    {
        run_transition(*push_exit, outgoing, true, false);
        run_transition(*push_enter, result, false, false);
    }
    return result;
}

ptr<circle::item> stack_view::pop()
{
    if (changing_ || pages_.size() <= 1)
    {
        return {};
    }

    finish_transitions();
    mutation_guard guard{changing_};
    item_ptr outgoing{pages_.back()};
    const bool take_focus = outgoing->focus;
    outgoing->focus = false;
    stop_following_size(outgoing);

    auto result = std::move(pages_.back());
    pages_.pop_back();

    activate_top(take_focus);
    publish_state();
    run_transition(*pop_exit, outgoing, true, true);
    run_transition(*pop_enter, *current_item, false, false);
    result->visible = true;
    return result;
}

item_ptr stack_view::replace(ptr<circle::item> page)
{
    if (changing_ || !page)
    {
        return {};
    }

    finish_transitions();
    mutation_guard guard{changing_};
    bool take_focus = false;
    ptr<circle::item> replaced;
    if (!pages_.empty())
    {
        take_focus = pages_.back()->focus;
        pages_.back()->focus = false;
        stop_following_size(item_ptr{pages_.back()});
        replaced = std::move(pages_.back());
        pages_.pop_back();
    }

    item_ptr result{page};
    pages_.push_back(std::move(page));
    attach_page(result);
    activate_top(take_focus);
    publish_state();
    if (replaced)
    {
        item_ptr outgoing{replaced};
        run_transition(*replace_exit, outgoing, true, true,
                       std::move(replaced));
        run_transition(*replace_enter, result, false, false);
    }
    return result;
}

void stack_view::clear()
{
    if (changing_ || pages_.empty())
    {
        return;
    }

    finish_transitions();
    mutation_guard guard{changing_};
    current_item.set(item_ptr{});
    for (auto& page : pages_)
    {
        item_ptr child{page};
        child->focus = false;
        release_page(child);
    }
    pages_.clear();
    publish_state();
}

item_ptr stack_view::get(int index) const
{
    if (index < 0 || index >= static_cast<int>(pages_.size()))
    {
        return {};
    }
    return item_ptr{pages_[static_cast<std::size_t>(index)]};
}

void stack_view::attach_page(item_ptr page)
{
    circle::item::add(page);
    page->x = 0;
    page->y = 0;
    page->width = BIND_EQ(width);
    page->height = BIND_EQ(height);
}

void stack_view::stop_following_size(item_ptr page)
{
    page->width.detach();
    page->height.detach();
}

void stack_view::release_page(item_ptr page)
{
    stop_following_size(page);
    detach_child(page);
}

void stack_view::publish_state()
{
    depth.set(static_cast<int>(pages_.size()));
    empty.set(pages_.empty());
    current_item.set(pages_.empty() ? item_ptr{} : item_ptr{pages_.back()});
}

void stack_view::update_implicit_size()
{
    // As in Qt, neither the theme nor the pages provide an implicit size.
    implicit_width = 0;
    implicit_height = 0;
}

bool stack_view::is_mouse_target() const
{
    return busy && effectively_enabled();
}

void stack_view::on_event(event& ev)
{
    if (!busy)
    {
        return;
    }
    if (ev.type == event_type::pointer)
    {
        ev.pointer.accepted = true;
    }
    else if (ev.type == event_type::wheel)
    {
        ev.wheel.accepted = true;
    }
}

void stack_view::activate_top(bool take_focus, const item_ptr& outgoing)
{
    auto current = pages_.empty() ? item_ptr{} : item_ptr{pages_.back()};
    for (auto& page : pages_)
    {
        item_ptr child{page};
        const bool active = child == current;
        if (!active)
        {
            child->focus = false;
        }
        // Keep an outgoing page's existing pointer grabs until release or
        // the end of its exit transition.
        if (child != outgoing)
        {
            child->visible = active;
        }
    }
    if (current && take_focus)
    {
        current->focus = true;
    }
}

} // namespace circle
