#include <circle/loader.hpp>

namespace circle {

loader::loader()
{
    active.value_changed() += [this] { reload(); };
    source_component.value_changed() += [this] {
        source_destroyed_.disconnect();
        auto source = *source_component;
        if (source)
        {
            source_destroyed_ =
                source.before_destroyed().connect([this] {
                    set_polish_needed();
                });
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

loader::~loader() = default;

void loader::reload()
{
    if (loading_)
    {
        set_polish_needed();
        return;
    }
    item_ = item_ptr{};
    item_owner_ = nullptr;
    implicit_width = implicit_height = 0;
    progress_ = 0;
    if (!active || !*source_component)
    {
        status_ = null;
        return;
    }
    status_ = loading;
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
}

void loader::instantiate()
{
    auto source = *source_component;
    if (!source || !active || loading_)
    {
        return;
    }
    loading_ = true;
    ptr<circle::item> next;
    try
    {
        next = source->create();
    }
    catch (...)
    {
        status_ = error;
        loading_ = false;
        return;
    }
    loading_ = false;
    if (source != *source_component || !active)
    {
        reload();
        return;
    }
    if (!next)
    {
        status_ = error;
        return;
    }
    implicit_width = *next->width;
    implicit_height = *next->height;
    next->width = BIND_EQ(width);
    next->height = BIND_EQ(height);
    auto self = circle::item::tracking_from(this);
    next->implicit_width.value_changed() += [self](unit value) mutable {
        if (self)
        {
            self->implicit_width = value;
        }
    };
    next->implicit_height.value_changed() += [self](unit value) mutable {
        if (self)
        {
            self->implicit_height = value;
        }
    };
    add(circle::item::tracking_from(next.get()));
    item_owner_ = std::move(next);
    item_ = circle::item::tracking_from(item_owner_.get());
    progress_ = 1;
    status_ = ready;
    loaded();
}
} // namespace circle
