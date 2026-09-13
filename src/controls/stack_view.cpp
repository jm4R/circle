#include <circle/controls/stack_view.hpp>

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
    clip = true;
    implicit_width = 0;
    implicit_height = 0;
}

stack_view::stack_view(ptr<circle::item> initial_item) : stack_view()
{
    push(std::move(initial_item));
}

item_ptr stack_view::push(ptr<circle::item> page)
{
    if (changing_ || !page)
        return {};

    mutation_guard guard{changing_};
    item_ptr result{page};
    const bool take_focus = *current_item_ && (*current_item_)->focus;

    pages_.push_back(std::move(page));
    attach_page(result);
    activate_top(take_focus);
    publish_state();
    return result;
}

ptr<circle::item> stack_view::pop()
{
    if (changing_ || pages_.size() <= 1)
        return {};

    mutation_guard guard{changing_};
    item_ptr outgoing{pages_.back()};
    const bool take_focus = outgoing->focus;
    outgoing->focus = false;
    release_page(outgoing);

    auto result = std::move(pages_.back());
    pages_.pop_back();
    result->visible = true;

    activate_top(take_focus);
    publish_state();
    return result;
}

item_ptr stack_view::replace(ptr<circle::item> page)
{
    if (changing_ || !page)
        return {};

    mutation_guard guard{changing_};
    bool take_focus = false;
    if (!pages_.empty())
    {
        item_ptr outgoing{pages_.back()};
        take_focus = outgoing->focus;
        outgoing->focus = false;
        release_page(outgoing);
        pages_.pop_back();
    }

    item_ptr result{page};
    pages_.push_back(std::move(page));
    attach_page(result);
    activate_top(take_focus);
    publish_state();
    return result;
}

void stack_view::clear()
{
    if (changing_ || pages_.empty())
        return;

    mutation_guard guard{changing_};
    current_item_ = item_ptr{};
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
        return {};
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

void stack_view::release_page(item_ptr page)
{
    page->width.detach();
    page->height.detach();
    detach_child(page);
}

void stack_view::publish_state()
{
    depth_ = static_cast<int>(pages_.size());
    empty_ = pages_.empty();
    current_item_ =
        pages_.empty() ? item_ptr{} : item_ptr{pages_.back()};
}

void stack_view::activate_top(bool take_focus)
{
    auto current =
        pages_.empty() ? item_ptr{} : item_ptr{pages_.back()};
    for (auto& page : pages_)
    {
        item_ptr child{page};
        const bool active = child == current;
        if (!active)
            child->focus = false;
        child->visible = active;
    }
    if (current && take_focus)
        current->focus = true;
}

} // namespace circle
