#include <circle/item.hpp>

#include <circle/window.hpp>

namespace circle {

item::item() : anchors{tracking_from(this)}
{
    redraw_on(x, y, width, height, visible, enabled);
    focus.value_changed().connect([this](bool value) {
        auto* wnd = window();
        if (!wnd)
            return;
        if (value)
            wnd->set_focus(this);
        else if (wnd->focused_item() == this)
            wnd->set_focus(nullptr);
    });
}

void item::add(item_ptr child)
{
    if (child->parent == this)
        return;
    //    if (child->parent)
    //        child->parent->remove(child);
    child->parent = tracking_from(this);
    children_.emplace_back(std::move(child));
}

window* item::window()
{
    return parent ? parent->window() : nullptr;
}

void item::render(gfx::context& ctx)
{
    if (visible)
    {
        draw(ctx);

        for (auto& child : children_)
            child->render(ctx);
    }
}

void item::draw(gfx::context ctx)
{
    // item doesn't have visual representation
}

void item::invalidate()
{
    // no caches to invalidate in base item
}

void item::redraw()
{
    if (auto* wnd = window())
    {
        wnd->request_update();
    }
}

} // namespace circle