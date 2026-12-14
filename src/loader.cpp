#include <circle/loader.hpp>
#include <private/implicit_size_binding.hpp>

namespace circle {

loader::loader()
{
    set_focus_scope(true);
    width = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_width), [this] {
            if (!destroying_)
            {
                width_explicit_ = true;
                set_polish_needed();
            }
        });
    height = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_height), [this] {
            if (!destroying_)
            {
                height_explicit_ = true;
                set_polish_needed();
            }
        });
    width.value_changed() += [this] { update_size(true); };
    height.value_changed() += [this] { update_size(true); };
    active.value_changed() += [this] { reload(); };
    source_component.value_changed() += [this] {
        source_destroyed_.disconnect();
        auto source = *source_component;
        if (source)
        {
            source_destroyed_ = source.before_destroyed().connect(
                [this] { set_polish_needed(); });
        }
        reload();
    };
    asynchronous.value_changed() += [this] {
        if (!asynchronous && status == loading)
        {
            instantiate();
        }
    };
}

loader::~loader()
{
    destroying_ = true;
    width.detach();
    height.detach();
}

void loader::reload()
{
    auto self = circle::item::tracking_from(this);
    const auto generation = ++generation_;
    auto still_current = [&] {
        return self && self->generation_ == generation;
    };
    if (loading_)
    {
        set_polish_needed();
        return;
    }
    item.set(item_ptr{});
    if (!still_current())
    {
        return;
    }
    item_owner_ = nullptr;
    if (!still_current())
    {
        return;
    }
    implicit_width = 0;
    if (!still_current())
    {
        return;
    }
    implicit_height = 0;
    if (!still_current())
    {
        return;
    }
    progress.set(*source_component ? 1.f : 0.f);
    if (!still_current())
    {
        return;
    }
    if (!active || !*source_component)
    {
        status.set(null);
        return;
    }
    status.set(loading);
    if (!still_current())
    {
        return;
    }
    if (asynchronous)
    {
        set_polish_needed();
    }
    else
    {
        instantiate();
    }
}

void loader::polish()
{
    if (!*source_component || !active)
    {
        reload();
    }
    else if (status == loading)
    {
        instantiate();
    }
    else if (active && *source_component && !item_owner_)
    {
        reload();
    }
    else
    {
        update_size();
    }
}

void loader::instantiate()
{
    auto source = *source_component;
    if (!source || !active || loading_)
    {
        return;
    }
    auto self = circle::item::tracking_from(this);
    const auto generation = generation_;
    auto still_current = [&] {
        return self && self->generation_ == generation;
    };
    loading_ = true;
    ptr<circle::item> next;
    try
    {
        next = source->create();
    }
    catch (...)
    {
        if (!self)
        {
            return;
        }
        loading_ = false;
        if (!still_current() || source != *source_component || !active)
        {
            reload();
            return;
        }
        status.set(error);
        return;
    }
    if (!self)
    {
        return;
    }
    loading_ = false;
    if (!still_current() || source != *source_component || !active)
    {
        reload();
        return;
    }
    if (!next)
    {
        status.set(error);
        return;
    }
    auto child = circle::item::tracking_from(next.get());
    auto size_changed = [self, child]() mutable {
        if (self && child && self->item_owner_.get() == child.get())
        {
            self->update_size();
        }
    };
    next->width.value_changed() += size_changed;
    next->height.value_changed() += size_changed;
    next->implicit_width.value_changed() += size_changed;
    next->implicit_height.value_changed() += size_changed;
    add(child);
    if (!still_current() || source != *source_component || !active)
    {
        return;
    }
    item_owner_ = std::move(next);
    update_size(true);
    if (!still_current() || !child || item_owner_.get() != child.get())
    {
        return;
    }
    item.set(child);
    if (!still_current() || !child || item_owner_.get() != child.get())
    {
        return;
    }
    status.set(ready);
    if (!still_current() || !child || item_owner_.get() != child.get())
    {
        return;
    }
    loaded();
}

void loader::update_size(bool loader_geometry_changed)
{
    if (!item_owner_)
    {
        return;
    }
    if (updating_size_)
    {
        geometry_update_pending_ |= loader_geometry_changed;
        return;
    }
    auto self = circle::item::tracking_from(this);
    auto child = circle::item::tracking_from(item_owner_.get());
    updating_size_ = true;
    auto still_current = [&] {
        return self && child && self->item_owner_.get() == child.get();
    };
    if (loader_geometry_changed && width_explicit_)
    {
        child->width = *width;
    }
    if (still_current() && loader_geometry_changed && height_explicit_)
    {
        child->height = *height;
    }
    if (still_current())
    {
        implicit_width =
            width_explicit_ ? *child->implicit_width : *child->width;
    }
    if (still_current())
    {
        implicit_height =
            height_explicit_ ? *child->implicit_height : *child->height;
    }
    if (self)
    {
        self->updating_size_ = false;
        if (std::exchange(self->geometry_update_pending_, false))
        {
            self->update_size(true);
        }
        else if (!still_current())
        {
            self->set_polish_needed();
        }
    }
}
} // namespace circle
