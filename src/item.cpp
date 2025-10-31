#include <circle/item.hpp>

#include <circle/window.hpp>

namespace circle {

item::item() : anchors{tracking_from(this)} {}

void item::add(item_ptr child)
{
    if (child->parent == this)
        return;
    //    if (child->parent)
    //        child->parent->remove(child);
    child->parent = tracking_from(this);
    children_.emplace_back(std::move(child));

    redraw_on(x, y, width, height, visible, enabled);
}

window* item::window()
{
    return parent ? parent->window() : nullptr;
}

void item::render(sdl::context& ctx)
{
    if (visible)
    {
        draw(ctx);

        for (auto& child : children_)
            child->render(ctx);
    }
}

void item::draw(sdl::context ctx)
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