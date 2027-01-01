#include <circle/item.hpp>

#include <circle/pointer_handler.hpp>

#include <circle/scene.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkRect.h>

#include <algorithm>

namespace circle {

namespace detail {

key_signal::key_signal() : alive_{std::make_shared<bool>(true)} {}

key_signal::~key_signal()
{
    *alive_ = false;
}

void key_signal::emit(key_event& ev)
{
    const auto alive = alive_;
    const bool accepted_before = ev.accepted;
    signal<key_event&>::emit(ev);
    // Only an acceptance by the connected handlers stops the item's own
    // handling; an event re-sent already accepted still reaches it.
    if (*alive && (accepted_before || !ev.accepted))
    {
        own_.emit(ev);
    }
}

} // namespace detail

void item::force_active_focus(circle::focus_reason reason)
{
    auto self = tracking_from(this);
    requested_focus_reason_ = reason;
    if (!scene())
    {
        focus_reason_ = reason;
    }
    if (focus)
    {
        on_focus_requested(true);
    }
    else
    {
        focus = true;
    }
    for (auto* scope = self ? self->enclosing_focus_scope() : nullptr; scope;
         scope = scope->enclosing_focus_scope())
    {
        if (!scope->parent())
        {
            break;
        }
        scope->requested_focus_reason_ = reason;
        if (scope->focus)
        {
            scope->on_focus_requested(true);
        }
        else
        {
            scope->focus = true;
        }
    }
}

item* item::enclosing_focus_scope()
{
    for (auto* current = parent_.get(); current;
         current = current->parent().get())
    {
        if (current->focus_scope_ || !current->parent())
        {
            return current;
        }
    }
    return nullptr;
}

item* item::deepest_scoped_focus()
{
    auto* current = this;
    while (current->focus_scope_ && current->scoped_focus_)
    {
        current = current->scoped_focus_.get();
    }
    return current;
}

bool item::focus_scope_receives_input() const
{
    return active_focus || (!parent_ && const_cast<item*>(this)->scene());
}

void item::on_focus_requested(bool requested)
{
    const auto reason =
        std::exchange(requested_focus_reason_, circle::focus_reason::other);
    auto* scope = enclosing_focus_scope();
    if (!requested)
    {
        if (scope && scope->scoped_focus_.get() == this)
        {
            scope->scoped_focus_ = {};
        }
        if (active_focus)
        {
            if (auto* owner = scene())
            {
                owner->set_active_focus(
                    scope && scope->focus_scope_ && scope->parent() ? scope
                                                                    : nullptr,
                    reason);
            }
        }
        return;
    }
    if (!scope)
    {
        return;
    }
    auto self = tracking_from(this);
    auto previous = std::exchange(scope->scoped_focus_, self);
    if (previous && previous.get() != this)
    {
        previous->requested_focus_reason_ = reason;
        previous->focus = false;
    }
    if (!self || scope->scoped_focus_ != self)
    {
        return;
    }
    if (auto* owner = scene(); owner && scope->focus_scope_receives_input())
    {
        owner->set_active_focus(deepest_scoped_focus(), reason);
    }
}

item_ptr item::next_item_in_focus_chain(bool forward)
{
    item* fence = this;
    while (!fence->tab_fence_ && fence->parent())
    {
        fence = fence->parent().get();
    }
    std::vector<item*> order;
    const auto collect = [&](item& current, auto& self) -> void {
        if (!current.visible || !current.enabled)
        {
            return;
        }
        order.push_back(&current);
        for (auto& child : current.children_)
        {
            if (child && !child->tab_fence_)
            {
                self(*child, self);
            }
        }
    };
    collect(*fence, collect);
    const auto is_candidate = [](const item* candidate) {
        return candidate->active_focus_on_tab;
    };
    const auto count = static_cast<std::ptrdiff_t>(order.size());
    const auto found = std::find(order.begin(), order.end(), this);
    std::ptrdiff_t start =
        found == order.end() ? (forward ? -1 : count) : found - order.begin();
    const std::ptrdiff_t step = forward ? 1 : -1;
    for (std::ptrdiff_t visited = 0; visited < count; ++visited)
    {
        start = (start + step + count) % count;
        if (order[static_cast<std::size_t>(start)] != this &&
            is_candidate(order[static_cast<std::size_t>(start)]))
        {
            return tracking_from(order[static_cast<std::size_t>(start)]);
        }
    }
    return tracking_from(this);
}

void item::release_scoped_focus()
{
    auto* scope = enclosing_focus_scope();
    if (!scope || !scope->scoped_focus_)
    {
        return;
    }
    for (auto* current = scope->scoped_focus_.get(); current;
         current = current->parent().get())
    {
        if (current == this)
        {
            scope->scoped_focus_ = {};
            return;
        }
    }
}

void item::adopt_requested_focus()
{
    auto* scope = enclosing_focus_scope();
    if (!scope)
    {
        return;
    }
    item_ptr requested;
    if (!focus_scope_)
    {
        requested = std::exchange(scoped_focus_, {});
    }
    if (focus)
    {
        if (requested && requested.get() != this)
        {
            requested->focus = false;
        }
        requested = tracking_from(this);
    }
    if (!requested || !requested->focus)
    {
        return;
    }
    if (scope->scoped_focus_ && scope->scoped_focus_ != requested)
    {
        requested->focus = false;
        return;
    }
    scope->scoped_focus_ = requested;
    if (auto* owner = scene(); owner && scope->focus_scope_receives_input())
    {
        owner->set_active_focus(requested->deepest_scoped_focus(),
                                circle::focus_reason::other);
    }
}

void item::yield_active_focus()
{
    auto* owner = scene();
    if (!owner || !owner->focused_item_)
    {
        return;
    }
    bool inside = false;
    for (auto* current = owner->focused_item_.get(); current;
         current = current->parent().get())
    {
        if (current == this)
        {
            inside = true;
            break;
        }
    }
    if (!inside)
    {
        return;
    }
    item* fallback = nullptr;
    for (auto* current = parent_.get(); current;
         current = current->parent().get())
    {
        if (current->focus_scope_ && current->parent() && current->active_focus)
        {
            fallback = current;
            break;
        }
    }
    owner->set_active_focus(fallback, circle::focus_reason::other);
}

constexpr int max_polish_iterations = 1000;

item::item() : anchors{tracking_from(this)}, layer{*this}
{
    children_changed += [this] { redraw(); };
    width = BIND_EQ(implicit_width);
    height = BIND_EQ(implicit_height);

    redraw_on(width, height, clip);
    auto presentation_changed = [this] {
        invalidate();
        redraw_presentation();
    };
    x.value_changed() += presentation_changed;
    y.value_changed() += presentation_changed;
    scale.value_changed() += presentation_changed;
    rotation.value_changed() += presentation_changed;
    opacity.value_changed() += presentation_changed;
    transform_origin.value_changed() += presentation_changed;
    visible.value_changed() += presentation_changed;
    enabled.value_changed() += presentation_changed;
    const auto reset_when_unavailable = [this](bool available) {
        if (!available)
        {
            if (auto* owner = scene())
            {
                owner->detach_subtree(*this);
            }
        }
    };
    visible.value_changed() += reset_when_unavailable;
    enabled.value_changed() += reset_when_unavailable;
    for (const auto* flag : {&visible_flag, &enabled_flag})
    {
        (this->*flag->value).value_changed() += [this, flag](bool value) {
            auto self = tracking_from(this);
            pass_to_children(*flag);
            if (self && value)
            {
                resume_active_focus();
            }
        };
    }
    z.value_changed().connect([this] {
        if (parent_)
        {
            parent_->paint_order_dirty_ = true;
            redraw_presentation();
        }
    });
    focus.value_changed().connect(
        [this](bool requested) { on_focus_requested(requested); });
}

item::~item()
{
    // If a derived constructor threw, the owner never sent before_destroyed.
    // Child teardown must not notify a partially destroyed parent.
    invalidate_tracking();
    // Usually done already by the parent's destroyed handler, which does not
    // run for an incomplete item.
    if (parent_ && parent_connections_)
    {
        parent_->forget_child_bounds(*this);
        parent_->children_dirty_ = true;
    }
    std::vector<item_ptr> orphans;
    for (auto& child : children_)
    {
        if (child && !child->parent_)
        {
            child->parent_connections_.reset();
            if (child->disabled_ || child->hidden_)
            {
                orphans.push_back(child);
            }
        }
    }
    children_.clear();
    paint_order_dirty_ = true;
    owning_items_.clear();
    for (auto& orphan : orphans)
    {
        for (const auto* flag : {&visible_flag, &enabled_flag})
        {
            if (orphan && !orphan->parent())
            {
                orphan->inherit(*flag, true);
            }
        }
    }
}

void item::add(item_ptr child)
{
    insert(std::move(child), last_child);
}

void item::insert(item_ptr child, std::size_t index)
{
    item& host = child_host();
    if (&host == this)
    {
        insert_child(std::move(child), index);
        return;
    }
    host.insert(std::move(child), index);
}

void item::insert_after(const item_ptr& sibling, item_ptr child)
{
    item& host = child_host();
    if (&host == this)
    {
        insert_child_after(sibling, std::move(child));
        return;
    }
    host.insert_after(sibling, std::move(child));
}

void item::own_child(ptr<item> child)
{
    item& host = child_host();
    if (&host == this)
    {
        add_owned_item(std::move(child));
        return;
    }
    host.own_child(std::move(child));
}

layout_attached& item::layout()
{
    if (!layout_)
    {
        layout_ = std::make_unique<layout_attached>();
    }
    return *layout_;
}

const layout_attached& item::layout() const
{
    return const_cast<item*>(this)->layout();
}

void item::insert_child(item_ptr child, std::size_t index)
{
    if (!child || child->parent() == this)
    {
        return;
    }
    for (auto* ancestor = this; ancestor; ancestor = ancestor->parent().get())
    {
        if (ancestor == child.get())
        {
            return;
        }
    }
    auto* old_scene = child->scene();
    auto* new_scene = scene();
    if (old_scene && old_scene != new_scene)
    {
        old_scene->detach_subtree(*child);
    }
    else if (old_scene && child->parent())
    {
        child->yield_active_focus();
    }
    child->release_scoped_focus();
    if (auto* old = child->parent().get())
    {
        old->forget_child_bounds(*child);
    }
    child->parent_connections_.reset();
    // Moving a source between trees must invalidate both cached ancestors.
    if (auto* old = child->parent().get())
    {
        old->children_.erase(
            std::remove(old->children_.begin(), old->children_.end(), child),
            old->children_.end());
        old->paint_order_dirty_ = true;
        auto owned = std::find_if(
            old->owning_items_.begin(), old->owning_items_.end(),
            [&](const auto& entry) { return entry.get() == child.get(); });
        if (owned != old->owning_items_.end() &&
            child->ownership_ == child_ownership::ordinary)
        {
            owning_items_.push_back(std::move(*owned));
            old->owning_items_.erase(owned);
        }
        old->publish_children_rect();
        old->children_changed();
    }
    child->parent_ = tracking_from(this);
    for (const auto* flag : {&visible_flag, &enabled_flag})
    {
        child->inherit(*flag, *(this->*flag->value));
        if (!child || child->parent() != this)
        {
            return;
        }
    }
    child->notify_theme_changed();
    child->adopt_requested_focus();
    auto* child_ptr = child.get();
    auto& links = child->parent_connections_.emplace();
    links.destroyed = child.before_destroyed().connect(
        [self = tracking_from(this), child_ptr, child] {
            if (!self || child_ptr->parent() != self)
            {
                return;
            }
            if (auto* owner = child_ptr->scene())
            {
                owner->detach_subtree(*child_ptr, &child);
            }
            self->children_dirty_ = true;
            self->forget_child_bounds(*child_ptr);
            self->publish_children_rect();
            self->children_changed.emit();
        });
    auto geom_changed = [self = tracking_from(this),
                         child](void (item::*update_bounds)(item&)) {
        return [self, child, update_bounds]() mutable {
            if (!self || !child || child->parent() != self)
            {
                return;
            }
            (self.get()->*update_bounds)(*child);
            self->publish_children_rect();
            self->child_geometry_changed.emit();
        };
    };
    const auto horizontal_changed =
        geom_changed(&item::update_horizontal_bounds);
    const auto vertical_changed = geom_changed(&item::update_vertical_bounds);
    links.x = child->x.value_changed().connect(horizontal_changed);
    links.y = child->y.value_changed().connect(vertical_changed);
    links.width = child->width.value_changed().connect(horizontal_changed);
    links.height = child->height.value_changed().connect(vertical_changed);
    links.visible = child->visible.value_changed().connect(
        [self = tracking_from(this), child]() mutable {
            if (!self || !child || child->parent() != self)
            {
                return;
            }
            self->on_child_visibility_changed(*child);
        });
    links.shown = detail::explicitly_visible(*child);
    // Like QQuickItem::childItems, indexes count only live children.
    cleanup_children();
    if (index > children_.size())
    {
        index = children_.size();
    }
    auto attached = child;
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index),
                     std::move(child));
    paint_order_dirty_ = true;
    update_horizontal_bounds(*attached);
    update_vertical_bounds(*attached);
    publish_children_rect();
    children_changed.emit();
    // Parent changes affect this child's anchors and items anchored to it,
    // even when its local geometry does not change.
    if (attached && attached->parent() == this)
    {
        attached->anchors.recalculate_horizontal();
    }
    if (attached && attached->parent() == this)
    {
        attached->anchors.recalculate_vertical();
    }
    if (attached && attached->parent() == this)
    {
        attached->anchors.horizontal_changed().emit();
    }
    if (attached && attached->parent() == this)
    {
        attached->anchors.vertical_changed().emit();
    }
}

void item::insert_child_after(const item_ptr& sibling, item_ptr child)
{
    cleanup_children();
    if (child && child != sibling && child->parent() == this)
    {
        const auto from = std::ranges::find(children_, child);
        const auto after = std::ranges::find(children_, sibling);
        if (after == children_.end())
        {
            std::rotate(from, from + 1, children_.end());
        }
        else if (from < after)
        {
            std::rotate(from, from + 1, after + 1);
        }
        else
        {
            std::rotate(after + 1, from, from + 1);
        }
        paint_order_dirty_ = true;
        redraw();
        children_changed();
        return;
    }
    std::size_t index = children_.size();
    for (std::size_t i = 0; i < children_.size(); ++i)
    {
        if (children_[i].get() == sibling.get())
        {
            index = i + 1;
            break;
        }
    }
    insert_child(std::move(child), index);
}

void item::order_children(const std::vector<item_ptr>& order)
{
    std::vector<item_ptr*> places;
    for (auto& child : children_)
    {
        if (child && std::ranges::find(order, child) != order.end())
        {
            places.push_back(&child);
        }
    }
    auto place = places.begin();
    for (const auto& child : order)
    {
        if (child && child->parent() == this && place != places.end())
        {
            **place++ = child;
        }
    }
    paint_order_dirty_ = true;
    redraw();
}

void item::set_polish_needed()
{
    if (!polish_needed_)
    {
        polish_needed_ = true;
        if (auto* owner = scene())
        {
            owner->enqueue_polish(*this);
        }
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
    if (auto* owner = scene())
    {
        owner->drain_polish_queue();
        return;
    }
    for (int iteration = 0;
         has_pending_polish() && iteration < max_polish_iterations; ++iteration)
    {
        polish_subtree();
    }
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

void item::polish_now()
{
    for (int iteration = 0;
         has_pending_polish() && iteration < max_polish_iterations; ++iteration)
    {
        polish_subtree();
    }
}

bool item::has_pending_polish() const
{
    if (polish_needed_)
    {
        return true;
    }
    for (const auto& child : children_)
    {
        if (child && child->has_pending_polish())
        {
            return true;
        }
    }
    return false;
}

bool item::accepts_external_anchor_target(const item&) const
{
    return false;
}

scene* item::scene()
{
    return parent_ ? parent_->scene() : nullptr;
}

const scene* item::scene() const
{
    return parent_ ? parent_->scene() : nullptr;
}

window* item::window()
{
    auto* owner = scene();
    return owner ? owner->as_window() : nullptr;
}

const window* item::window() const
{
    const auto* owner = scene();
    return owner ? owner->as_window() : nullptr;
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
    if (detail::explicitly_visible(*this) && hidden_source_refs_ == 0 &&
        ctx.canvas &&
        !(positioner_cull_parent_ && positioner_cull_parent_ == parent_))
    {
        ensure_polished();
        ctx.canvas->save();
        apply_transform(ctx);

        gfx::context item_ctx = ctx;
        item_ctx.opacity =
            gfx::clamp_opacity(ctx.opacity) * gfx::clamp_opacity(*opacity);

        if (layer.enabled)
        {
            layer.render(item_ctx);
        }
        else
        {
            render_content(item_ctx);
        }
        ctx.canvas->restore();
    }
}

void item::render_content(gfx::context ctx)
{
    // As in Qt Quick, clip bounds the item's own painting and its children.
    ctx.canvas->save();
    if (clip)
    {
        ctx.canvas->clipRect(SkRect::MakeWH(*width, *height));
    }
    if (has_negative_z_children())
    {
        render_children(ctx, true);
    }
    draw(ctx);
    render_children(ctx, false);
    ctx.canvas->restore();
}

bool item::has_negative_z_children()
{
    const auto& ordered = paint_order();
    return !ordered.empty() && *ordered.front()->z < 0;
}

void item::render_children(gfx::context ctx, bool negative_z)
{
    for (auto* child : paint_order())
    {
        if (child && (*child->z < 0) == negative_z)
        {
            child->render(ctx);
        }
    }
}

void item::render_source(gfx::context ctx)
{
    ensure_polished();
    ctx.opacity = 1.0f;
    render_content(ctx);
}

bool item::is_texture_provider() const
{
    return *layer.enabled;
}

gfx::texture item::texture(gfx::context ctx)
{
    return layer.enabled ? layer.texture(ctx) : gfx::texture{};
}

void item::ref_hidden_source()
{
    ++hidden_source_refs_;
    redraw_presentation();
}

void item::deref_hidden_source()
{
    if (hidden_source_refs_ != 0)
    {
        --hidden_source_refs_;
        redraw_presentation();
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

std::pair<float, float> item::from_children_space(float child_x,
                                                  float child_y) const
{
    return {child_x, child_y};
}

std::pair<float, float> item::map_to_local(float scene_x, float scene_y) const
{
    if (!parent_)
    {
        return to_local(scene_x, scene_y);
    }
    const auto [plx, ply] = parent_->map_to_local(scene_x, scene_y);
    const auto [cx, cy] = parent_->to_children_space(plx, ply);
    return to_local(cx, cy);
}

std::pair<float, float> item::map_to_scene(float local_x, float local_y) const
{
    const SkPoint mapped = transform_matrix().mapPoint({local_x, local_y});
    if (!parent_)
    {
        return {mapped.x(), mapped.y()};
    }
    const auto [px, py] = parent_->from_children_space(mapped.x(), mapped.y());
    return parent_->map_to_scene(px, py);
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

void item::register_pointer_handler(pointer_handler* handler)
{
    pointer_handlers_.erase(
        std::remove_if(pointer_handlers_.begin(), pointer_handlers_.end(),
                       [](const auto& entry) { return !entry; }),
        pointer_handlers_.end());
    pointer_handlers_.push_back(pointer_handler::tracking_from(handler));
}

void item::unregister_pointer_handler(pointer_handler* handler)
{
    for (auto& entry : pointer_handlers_)
    {
        if (entry.get() == handler)
        {
            entry = {};
        }
    }
}

void item::collect_pointer_handlers(
    float parent_x, float parent_y,
    std::vector<tracking_ptr<pointer_handler>>& handlers)
{
    if (!visible || blocks_child_pointer_input_)
    {
        return;
    }

    const auto [lx, ly] = to_local(parent_x, parent_y);
    if (clip && !contains_local(lx, ly))
    {
        return;
    }

    ensure_polished();
    const auto ordered = paint_order();

    const auto [cx, cy] = to_children_space(lx, ly);
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
    {
        (*it)->collect_pointer_handlers(cx, cy, handlers);
    }

    const auto scene_point = map_to_scene(lx, ly);
    for (auto& handler : pointer_handlers_)
    {
        if (handler && handler->accepts_initial_point(scene_point.first,
                                                      scene_point.second))
        {
            handlers.push_back(handler);
        }
    }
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
    if (blocks_child_pointer_input_)
    {
        return is_mouse_target() && contains_local(lx, ly) ? this : nullptr;
    }

    ensure_polished();
    const auto ordered = paint_order();

    const auto [cx, cy] = to_children_space(lx, ly);
    auto child = ordered.rbegin();
    for (; child != ordered.rend() && *(*child)->z >= 0; ++child)
    {
        if (auto* target = (*child)->find_mouse_target(cx, cy))
        {
            return target;
        }
    }
    if (is_mouse_target() && contains_local(lx, ly))
    {
        return this;
    }
    for (; child != ordered.rend(); ++child)
    {
        if (auto* target = (*child)->find_mouse_target(cx, cy))
        {
            return target;
        }
    }

    return nullptr;
}

void item::collect_items_at(float parent_x, float parent_y,
                            std::vector<item_ptr>& found, bool pointer_order)
{
    if (!visible)
    {
        return;
    }

    const auto [lx, ly] = to_local(parent_x, parent_y);
    if (clip && !contains_local(lx, ly))
    {
        return;
    }
    if (blocks_child_pointer_input_)
    {
        if (contains_local(lx, ly))
        {
            found.push_back(tracking_from(this));
        }
        return;
    }

    ensure_polished();
    const auto ordered = paint_order();

    const auto [cx, cy] = to_children_space(lx, ly);
    bool visited_self = false;
    const auto visit_self = [&] {
        if (contains_local(lx, ly))
        {
            found.push_back(tracking_from(this));
        }
        visited_self = true;
    };
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
    {
        if (pointer_order && !visited_self && *(*it)->z < 0)
        {
            visit_self();
        }
        (*it)->collect_items_at(cx, cy, found, pointer_order);
    }
    if (!visited_self)
    {
        visit_self();
    }
}

bool item::overrides_shortcut(const key_event&) const
{
    return false;
}

ptr<item> item::take_retained_item(const item_ptr& child)
{
    if (!child || child->ownership_ != child_ownership::retained)
    {
        return {};
    }

    const auto owned = std::find_if(
        owning_items_.begin(), owning_items_.end(),
        [&](const auto& entry) { return entry.get() == child.get(); });
    if (owned == owning_items_.end())
    {
        return {};
    }

    auto result = std::move(*owned);
    owning_items_.erase(owned);
    result->ownership_ = child_ownership::ordinary;
    return result;
}

bool item::detach_child(item_ptr child)
{
    if (!child || child->parent() != this)
    {
        return false;
    }

    if (child->ownership_ != child_ownership::retained &&
        std::any_of(
            owning_items_.begin(), owning_items_.end(),
            [&](const auto& entry) { return entry.get() == child.get(); }))
    {
        return false;
    }

    const auto position =
        std::find_if(children_.begin(), children_.end(),
                     [&](const auto& entry) { return entry == child; });
    if (position == children_.end())
    {
        return false;
    }

    if (auto* owner = child->scene())
    {
        owner->detach_subtree(*child);
    }
    child->release_scoped_focus();
    forget_child_bounds(*child);
    child->parent_connections_.reset();
    children_.erase(position);
    paint_order_dirty_ = true;
    child->parent_ = item_ptr{};
    child->notify_scene_left();
    publish_children_rect();
    children_changed.emit();
    for (const auto* flag : {&visible_flag, &enabled_flag})
    {
        if (child && !child->parent())
        {
            child->inherit(*flag, true);
        }
    }
    if (child && !child->parent())
    {
        child->anchors.recalculate_horizontal();
    }
    if (child && !child->parent())
    {
        child->anchors.recalculate_vertical();
    }
    if (child && !child->parent())
    {
        child->anchors.horizontal_changed().emit();
    }
    if (child && !child->parent())
    {
        child->anchors.vertical_changed().emit();
    }
    return true;
}

void item::cleanup_children()
{
    if (children_dirty_)
    {
        children_.erase(
            std::remove_if(children_.begin(), children_.end(),
                           [](const auto& c) { return c.get() == nullptr; }),
            children_.end());
        children_dirty_ = false;
        paint_order_dirty_ = true;
    }
}

// Like Qt Quick, z only changes the stacking order; children() keeps the
// declaration order that positioners and focus chains use.
const std::vector<item*>& item::paint_order()
{
    cleanup_children();
    if (paint_order_dirty_)
    {
        paint_order_.clear();
        paint_order_.reserve(children_.size());
        for (auto& child : children_)
        {
            paint_order_.push_back(child.get());
        }
        std::stable_sort(
            paint_order_.begin(), paint_order_.end(),
            [](const item* a, const item* b) { return *a->z < *b->z; });
        paint_order_dirty_ = false;
    }
    return paint_order_;
}

void item::draw(gfx::context ctx)
{
    // item doesn't have visual representation
}

void item::update_horizontal_bounds(item& child)
{
    replace_child_span(horizontal_bounds_, child,
                       &parent_connections::horizontal,
                       detail::child_span{*child.x, *child.x + *child.width,
                                          detail::explicitly_visible(child)});
}

void item::update_vertical_bounds(item& child)
{
    replace_child_span(vertical_bounds_, child, &parent_connections::vertical,
                       detail::child_span{*child.y, *child.y + *child.height,
                                          detail::explicitly_visible(child)});
}

void item::forget_child_bounds(item& child)
{
    replace_child_span(horizontal_bounds_, child,
                       &parent_connections::horizontal, std::nullopt);
    replace_child_span(vertical_bounds_, child, &parent_connections::vertical,
                       std::nullopt);
}

void item::replace_child_span(detail::axis_bounds& bounds, item& child,
                              span_slot slot,
                              std::optional<detail::child_span> next)
{
    if (!child.parent_connections_)
    {
        return;
    }
    const auto previous =
        std::exchange((*child.parent_connections_).*slot, next);
    if (previous == next)
    {
        return;
    }
    // Adding first lets a growing child move the edge without a rebuild.
    if (next)
    {
        bounds.add(*next);
    }
    if (!previous || bounds.remove(*previous))
    {
        return;
    }
    bounds = {};
    for (const auto& sibling : children_)
    {
        // Counted spans, not live geometry: a sibling whose change is still
        // being delivered must be removed later with the value added here.
        if (sibling && sibling->parent_connections_)
        {
            if (const auto& span = (*sibling->parent_connections_).*slot)
            {
                bounds.add(*span);
            }
        }
    }
}

void item::publish_children_rect()
{
    children_width.set(horizontal_bounds_.visible_end());
    children_height.set(vertical_bounds_.visible_end());
    children_rect.set(rect{horizontal_bounds_.start(), vertical_bounds_.start(),
                           horizontal_bounds_.length(),
                           vertical_bounds_.length()});
}

void item::on_child_visibility_changed(item& child)
{
    const bool shown = detail::explicitly_visible(child);
    if (std::exchange(child.parent_connections_->shown, shown) == shown)
    {
        return;
    }
    update_horizontal_bounds(child);
    update_vertical_bounds(child);
    auto self = tracking_from(this);
    publish_children_rect();
    if (self)
    {
        child_visibility_changed.emit();
    }
}

const item::inherited_flag item::enabled_flag{
    &item::enabled, &item::disabled_,
    "An intercepted item::enabled cannot follow a disabled ancestor."};
const item::inherited_flag item::visible_flag{
    &item::visible, &item::hidden_,
    "An intercepted item::visible cannot follow a hidden ancestor."};

void item::pass_to_children(const inherited_flag& flag)
{
    auto self = tracking_from(this);
    auto& own = this->*flag.value;
    const bool value = *own;
    const auto snapshot = children_;
    for (const auto& child : snapshot)
    {
        // A handler can change this item or the tree.
        if (!self || *own != value)
        {
            return;
        }
        if (child && child->parent() == self)
        {
            child->inherit(flag, value);
        }
    }
}

// As in Qt Quick, an item enabled or shown again gets back the active focus it
// still requests, unless its scope has given it to another item.
void item::resume_active_focus()
{
    auto* owner = scene();
    auto* scope = enclosing_focus_scope();
    if (!focus || !enabled || !visible || !owner || !scope ||
        scope->scoped_focus_.get() != this ||
        !scope->focus_scope_receives_input())
    {
        return;
    }
    owner->set_active_focus(deepest_scoped_focus(),
                            circle::focus_reason::other);
}

void item::inherit(const inherited_flag& flag, bool parent_value)
{
    auto& value = this->*flag.value;
    auto& current = this->*flag.state;
    if (parent_value == !current)
    {
        return;
    }
    if (parent_value)
    {
        const auto state = std::move(current);
        state->writes.reset();
        value.set_current_value(state->assigned);
        return;
    }
    auto state = std::make_unique<turned_off>();
    state->assigned = *value;
    try
    {
        state->writes =
            value.intercept([this, &flag](change_request<bool>& request) {
                auto& state = this->*flag.state;
                if (!state)
                {
                    return;
                }
                const bool changed =
                    std::exchange(state->assigned, request.value()) !=
                    request.value();
                request.defer();
                if (!changed || &flag != &visible_flag)
                {
                    return;
                }
                // An effect can still show an item inside a hidden source.
                auto self = tracking_from(this);
                invalidate();
                redraw_presentation();
                if (self && parent_ && parent_connections_)
                {
                    parent_->on_child_visibility_changed(*this);
                }
            });
    }
    catch (const std::logic_error&)
    {
        report_diagnostic({diagnostic_category::other, flag.conflict});
        return;
    }
    current = std::move(state);
    const auto writes = current->writes;
    writes.publish(false);
}

void item::adjust_theme(std::function<void(theme&)> adjust)
{
    theme_adjustment_ =
        adjust
            ? std::make_unique<std::function<void(theme&)>>(std::move(adjust))
            : nullptr;
    notify_theme_changed();
}

theme item::resolved_theme() const
{
    auto result = [this] {
        if (parent_)
        {
            return parent_->resolved_theme();
        }
        const auto* owner = scene();
        return owner ? *owner->theme : light_theme();
    }();
    if (theme_adjustment_)
    {
        (*theme_adjustment_)(result);
    }
    return result;
}

void item::notify_theme_changed()
{
    on_theme_changed();
    cleanup_children();
    for (auto& child : children_)
    {
        if (child)
        {
            child->notify_theme_changed();
        }
    }
    redraw();
    scene_updated_();
}

void item::notify_scene_left()
{
    auto self = tracking_from(this);
    scene_updated_();
    if (!self)
    {
        return;
    }
    const auto snapshot = children_;
    for (const auto& child : snapshot)
    {
        if (child)
        {
            child->notify_scene_left();
        }
    }
}

void item::invalidate()
{
    // no caches to invalidate in base item
}

void item::redraw()
{
    if (notifying_visual_)
    {
        return;
    }
    ++content_revision_;
    redraw_presentation();
}

void item::redraw_presentation()
{
    // Effect dependencies can form cycles independently of the item tree.
    if (notifying_visual_)
    {
        return;
    }
    notifying_visual_ = true;
    ++visual_revision_;
    visual_changed();
    if (parent_)
    {
        parent_->redraw();
    }
    else if (auto* owner = scene())
    {
        owner->hover_dirty_ = true;
        owner->request_update();
    }
    notifying_visual_ = false;
}

} // namespace circle
