#include <circle/item.hpp>

#include <circle/window.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkRect.h>

#include <algorithm>

namespace circle {

namespace {

std::vector<item_ptr>& polish_queue()
{
    static std::vector<item_ptr> queue;
    return queue;
}

constexpr int max_polish_iterations = 1000;

} // namespace

item::item() : anchors{tracking_from(this)}
{
    width = BIND_EQ(implicit_width);
    height = BIND_EQ(implicit_height);

    redraw_on(x, y, width, height, scale, rotation, opacity, transform_origin,
              visible, enabled, clip);
    z.value_changed().connect([this] {
        if (parent)
        {
            parent->children_dirty_ = true;
            redraw();
        }
    });
    focus.value_changed().connect([this](bool value) {
        auto* wnd = window();
        if (!wnd)
        {
            return;
        }
        if (value)
        {
            wnd->set_focus(this);
        }
        else if (wnd->focused_item() == this)
        {
            wnd->set_focus(nullptr);
        }
    });
}

item::~item()
{
    children_.clear();
    owning_items_.clear();
}

void item::add(item_ptr child)
{
    insert(std::move(child), children_.size());
}

void item::insert(item_ptr child, std::size_t index)
{
    if (child->parent == this)
    {
        return;
    }
    child->parent = tracking_from(this);
    child.before_destroyed().connect([this] {
        children_dirty_ = true;
        recalculate_children_rect();
        children_changed.emit();
    });
    auto geom_changed = [this] {
        recalculate_children_rect();
        child_geometry_changed.emit();
    };
    child->x.value_changed().connect(geom_changed);
    child->y.value_changed().connect(geom_changed);
    child->width.value_changed().connect(geom_changed);
    child->height.value_changed().connect(geom_changed);
    child->visible.value_changed().connect([this] {
        recalculate_children_rect();
        child_visibility_changed.emit();
    });

    if (index > children_.size())
    {
        index = children_.size();
    }
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index),
                     std::move(child));
    children_dirty_ = true;
    recalculate_children_rect();
    children_changed.emit();
}

void item::insert_after(const item_ptr& sibling, item_ptr child)
{
    std::size_t index = children_.size();
    for (std::size_t i = 0; i < children_.size(); ++i)
    {
        if (children_[i].get() == sibling.get())
        {
            index = i + 1;
            break;
        }
    }
    insert(std::move(child), index);
}

void item::set_polish_needed()
{
    if (!polish_needed_)
    {
        polish_needed_ = true;
        polish_queue().push_back(tracking_from(this));
    }
    redraw();
}

void item::ensure_polished()
{
    // Compact first, so polish() always sees a list without null slots.
    cleanup_children();
    if (polish_needed_)
    {
        polish_needed_ = false;
        polish();
    }
}

void item::polish_tree()
{
    polish_subtree();
    drain_polish_queue();
}

void item::polish_subtree()
{
    cleanup_children();
    // Indexed loop: a child's polish() may append to children_.
    for (std::size_t i = 0; i < children_.size(); ++i)
    {
        if (children_[i])
        {
            children_[i]->polish_subtree();
        }
    }
    ensure_polished();
}

void item::drain_polish_queue()
{
    auto& queue = polish_queue();
    for (int i = 0; !queue.empty(); ++i)
    {
        item_ptr next = std::move(queue.back());
        queue.pop_back();
        if (!next)
        {
            continue;
        }
        next->ensure_polished();
        if (i > max_polish_iterations)
        {
            queue.clear();
            break;
        }
    }
}

window* item::window()
{
    return parent ? parent->window() : nullptr;
}

SkMatrix item::transform_matrix() const
{
    SkMatrix matrix;
    matrix.preTranslate(static_cast<float>(*x), static_cast<float>(*y));

    const auto [ox, oy] = origin_offset();
    matrix.preTranslate(ox, oy);
    matrix.preRotate(*rotation);
    matrix.preScale(*scale, *scale);
    matrix.preTranslate(-ox, -oy);

    return matrix;
}

void item::apply_transform(gfx::context& ctx) const
{
    ctx.canvas->concat(transform_matrix());
}

std::pair<float, float> item::origin_offset() const
{
    const float w = static_cast<float>(*width);
    const float h = static_cast<float>(*height);
    switch (*transform_origin)
    {
    case top_left:
        return {0.0f, 0.0f};
    case top:
        return {w / 2.0f, 0.0f};
    case top_right:
        return {w, 0.0f};
    case left:
        return {0.0f, h / 2.0f};
    case center:
        return {w / 2.0f, h / 2.0f};
    case right:
        return {w, h / 2.0f};
    case bottom_left:
        return {0.0f, h};
    case bottom:
        return {w / 2.0f, h};
    case bottom_right:
        return {w, h};
    }
    return {w / 2.0f, h / 2.0f};
}

void item::render(gfx::context& ctx)
{
    if (visible)
    {
        ensure_polished();
        ctx.canvas->save();
        apply_transform(ctx);

        gfx::context item_ctx = ctx;
        item_ctx.opacity = gfx::clamp_opacity(ctx.opacity) *
                           gfx::clamp_opacity(*opacity);

        draw(item_ctx);
        cleanup_children();
        if (clip)
        {
            ctx.canvas->save();
            ctx.canvas->clipRect(SkRect::MakeXYWH(0, 0, width, height));
        }
        for (auto& child : children_)
        {
            child->render(item_ctx);
        }
        if (clip)
        {
            ctx.canvas->restore();
        }
        ctx.canvas->restore();
    }
}

std::pair<float, float> item::to_local(float parent_x, float parent_y) const
{
    const auto inverse = transform_matrix().invert();
    if (!inverse)
    {
        return {parent_x - static_cast<float>(*x),
                parent_y - static_cast<float>(*y)};
    }

    const SkPoint local = inverse->mapPoint({parent_x, parent_y});
    return {local.x(), local.y()};
}

std::pair<float, float> item::to_children_space(float local_x,
                                                 float local_y) const
{
    return {local_x, local_y};
}

std::pair<float, float> item::map_to_local(float device_x, float device_y) const
{
    if (!parent)
    {
        return to_local(device_x, device_y);
    }
    const auto [plx, ply] = parent->map_to_local(device_x, device_y);
    const auto [cx, cy] = parent->to_children_space(plx, ply);
    return to_local(cx, cy);
}

bool item::contains_local(float local_x, float local_y) const
{
    return local_x >= 0.0f && local_y >= 0.0f &&
           local_x < static_cast<float>(*width) &&
           local_y < static_cast<float>(*height);
}

bool item::contains_point(float abs_x, float abs_y) const
{
    const auto [lx, ly] = map_to_local(abs_x, abs_y);
    return contains_local(lx, ly);
}

bool item::is_mouse_target() const
{
    return false;
}

item* item::find_mouse_target(float parent_x, float parent_y)
{
    if (!visible)
    {
        return nullptr;
    }

    const auto [lx, ly] = to_local(parent_x, parent_y);

    if (clip && !contains_local(lx, ly))
    {
        return nullptr;
    }

    ensure_polished();
    cleanup_children();

    const auto [cx, cy] = to_children_space(lx, ly);
    for (auto it = children_.rbegin(); it != children_.rend(); ++it)
    {
        if (auto* target = (*it)->find_mouse_target(cx, cy))
        {
            return target;
        }
    }

    if (is_mouse_target() && contains_local(lx, ly))
    {
        return this;
    }

    return nullptr;
}

void item::cleanup_children()
{
    if (children_dirty_)
    {
        children_.erase(
            std::remove_if(children_.begin(), children_.end(),
                           [](const auto& c) { return c.get() == nullptr; }),
            children_.end());
        std::stable_sort(
            children_.begin(), children_.end(),
            [](const auto& a, const auto& b) { return *a->z < *b->z; });
        children_dirty_ = false;
    }
}

void item::draw(gfx::context ctx)
{
    // item doesn't have visual representation
}

void item::recalculate_children_rect()
{
    unit max_w{0};
    unit max_h{0};
    for (const auto& child : children_)
    {
        if (!child || !child->visible)
        {
            continue;
        }
        const unit right = child->x + child->width;
        const unit bottom = child->y + child->height;
        if (right > max_w)
        {
            max_w = right;
        }
        if (bottom > max_h)
        {
            max_h = bottom;
        }
    }
    children_width = max_w;
    children_height = max_h;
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