#include <circle/accessibility.hpp>

#include "private/accessible_delegate.hpp"

#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <algorithm>
#include <array>

namespace circle {

namespace detail {

rect scene_bounds(const item& value)
{
    const std::array<std::pair<float, float>, 4> corners{
        value.map_to_scene(0, 0), value.map_to_scene(*value.width, 0),
        value.map_to_scene(0, *value.height),
        value.map_to_scene(*value.width, *value.height)};
    float left = corners[0].first;
    float top = corners[0].second;
    float right = left;
    float bottom = top;
    for (const auto& [x, y] : corners)
    {
        left = std::min(left, x);
        top = std::min(top, y);
        right = std::max(right, x);
        bottom = std::max(bottom, y);
    }
    return {left, top, right - left, bottom - top};
}

accessible_node describe_delegate(const item& delegate, accessible_role role)
{
    accessible_node result;
    auto own = describe(delegate);
    if (own.role == accessible_role::no_role || own.role == role)
    {
        static_cast<accessible_description&>(result) = std::move(own);
        delegate.collect_accessible_children(result.children);
    }
    else
    {
        collect_accessible(delegate, result.children);
    }
    result.role = role;
    result.source = item::tracking_from(const_cast<item*>(&delegate));
    result.bounds = scene_bounds(delegate);
    return result;
}

} // namespace detail

void collect_accessible(const item& value, std::vector<accessible_node>& nodes)
{
    if (!value.visible)
    {
        return;
    }
    const auto description = describe(value);
    const auto* overrides = value.find_attached<accessible>();
    if (description.role == accessible_role::no_role ||
        (overrides && *overrides->ignored))
    {
        value.collect_accessible_children(nodes);
        return;
    }
    accessible_node node;
    static_cast<accessible_description&>(node) = description;
    node.source = item::tracking_from(const_cast<item*>(&value));
    node.bounds = detail::scene_bounds(value);
    value.collect_accessible_children(node.children);
    nodes.push_back(std::move(node));
}

void item::collect_accessible_children(
    std::vector<accessible_node>& nodes) const
{
    for (const auto& child : children())
    {
        if (child)
        {
            collect_accessible(*child, nodes);
        }
    }
}

accessible::accessible(item& owner) : owner_{owner}
{
    const auto changed = [this] { owner_.request_semantic_update(); };
    role.value_changed() += changed;
    name.value_changed() += changed;
    description.value_changed() += changed;
    ignored.value_changed() += changed;
}

accessible_description describe(const item& value)
{
    accessible_description result;
    value.describe_accessibility(result);
    if (!value.enabled)
    {
        result.states |= accessible_state::disabled;
    }
    if (const auto* overrides = value.find_attached<accessible>())
    {
        if (*overrides->role != accessible_role::no_role)
        {
            result.role = *overrides->role;
        }
        if (!overrides->name->empty())
        {
            result.name = *overrides->name;
        }
        if (!overrides->description->empty())
        {
            result.description = *overrides->description;
        }
    }
    return result;
}

void item::describe_accessibility(accessible_description& description) const
{
    if (active_focus_on_tab)
    {
        description.states |= accessible_state::focusable;
        description.actions |= accessible_action::set_focus;
    }
    if (active_focus)
    {
        description.states |= accessible_state::focused;
    }
}

bool item::perform_accessibility_action(accessible_action)
{
    return false;
}

bool item::perform_part_accessibility_action(int, accessible_action)
{
    return false;
}

bool item::perform_child_accessibility_action(item&, accessible_action)
{
    return false;
}

accessible_node scene::accessibility_tree() const
{
    accessible_node result;
    result.role = accessible_role::pane;
    result.bounds = {0, 0, *width, *height};
    result.source = item::tracking_from(root_.get());
    for (const auto& child : root_->children())
    {
        if (child)
        {
            collect_accessible(*child, result.children);
        }
    }
    return result;
}

bool scene::perform_accessibility_action(item& target, accessible_action action,
                                         int part)
{
    runtime_->require_owner_thread();
    if (target.scene() != this || !target.visible || !target.enabled)
    {
        return false;
    }
    if (part >= 0)
    {
        return target.perform_part_accessibility_action(part, action);
    }
    if (action == accessible_action::set_focus)
    {
        target.force_active_focus(circle::focus_reason::other);
        return true;
    }
    if (target.perform_accessibility_action(action))
    {
        return true;
    }
    for (auto* owner = target.parent().get(); owner;
         owner = owner->parent().get())
    {
        if (owner->perform_child_accessibility_action(target, action))
        {
            return true;
        }
    }
    return false;
}

void scene::set_accessibility_adapter(circle::accessibility_adapter* adapter)
{
    if (accessibility_adapter_ == adapter)
    {
        return;
    }
    if (auto* previous = std::exchange(accessibility_adapter_, adapter))
    {
        previous->detached(*this);
    }
    accessibility_dirty_ = true;
    flush_accessibility();
}

void item::request_semantic_update()
{
    if (auto* owner = scene())
    {
        owner->invalidate_accessibility();
    }
}

void scene::invalidate_accessibility()
{
    accessibility_dirty_ = true;
    if (accessibility_adapter_)
    {
        request_update();
    }
}

void scene::flush_accessibility()
{
    if (accessibility_adapter_ && accessibility_dirty_)
    {
        accessibility_dirty_ = false;
        accessibility_adapter_->tree_changed(*this);
    }
}

} // namespace circle
