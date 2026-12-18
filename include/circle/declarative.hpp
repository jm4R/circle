#pragma once

#include <circle/item.hpp>
#include <circle/repeater.hpp>

#include <type_traits>

namespace circle::detail {

template <typename T, typename = void>
struct fwd_declared : public std::false_type
{
};

template <typename T>
struct fwd_declared<T, std::void_t<typename T::type>> : public std::true_type
{
    using type = typename T::type;
};

template <typename T>
::circle::ptr<T> make_declared()
{
    if constexpr (std::is_default_constructible_v<T>)
    {
        return ::circle::make_ptr<T>();
    }
    else
    {
        return {};
    }
}

struct no_anchors
{
};

template <typename T>
decltype(auto) anchors_of(T& value)
{
    if constexpr (std::is_base_of_v<::circle::item, T>)
    {
        return (value.anchors);
    }
    else
    {
        return no_anchors{};
    }
}

template <typename Tag, typename ComponentT, typename RootT, typename ParentT>
auto c_get_declared_or_add(RootT& root, ParentT& parent)
{
    // Through item&, so a child named like item::add cannot hide it.
    ::circle::item& host = parent;
    if constexpr (circle::detail::fwd_declared<Tag>::value)
    {
        auto& declared = Tag::slot(root);
        if constexpr (std::is_base_of_v<::circle::item, ComponentT>)
        {
            host.add(::circle::tracking_ptr{declared});
        }
        else if (!declared)
        {
            declared = ::circle::detail::make_child_object<ComponentT>(parent);
        }
        return ::circle::tracking_ptr{declared};
    }
    else
    {
        return host.template add<ComponentT>();
    }
}

} // namespace circle::detail

#define COMPONENT(base, name) struct name : public base

#define DECLARE(component_type, name)                                          \
public:                                                                        \
    ::circle::ptr<component_type> name =                                       \
        ::circle::detail::make_declared<component_type>();                     \
                                                                               \
protected:                                                                     \
    struct c_##name##_tag                                                      \
    {                                                                          \
        using type = component_type;                                           \
        template <typename RootT>                                              \
        static ::circle::ptr<component_type>& slot(RootT& comp)                \
        {                                                                      \
            return comp.name;                                                  \
        }                                                                      \
    };                                                                         \
                                                                               \
public:

#define BODY(name)                                                             \
public:                                                                        \
    using component_t = name;                                                  \
    explicit name()                                                            \
    {                                                                          \
        c_body(tracking_from_this<name>(), *this, this->anchors);              \
    }                                                                          \
                                                                               \
    static void c_body(::circle::tracking_ptr<name> root, name& obj,           \
                       ::circle::anchors& anchors)

#define CHILD(type, name)                                                      \
    static_assert(std::is_base_of_v<::circle::object, type>,                   \
                  "Only objects can be children");                             \
    ::circle::tracking_ptr<type> name =                                        \
        ::circle::detail::c_get_declared_or_add<struct c_##name##_tag, type>(  \
            *root, obj);                                                       \
    if (auto parent = tracking_from(&obj); true)                               \
        if (type& obj = *name; true)                                           \
            if (auto&& anchors = ::circle::detail::anchors_of(obj); true)

#define CHILDREN(model_ref, type)                                              \
    ::circle::detail::make_repeat_builder<type>(obj, model_ref) +              \
        [root](type & obj, ::circle::property<int> & index,                    \
               ::circle::property<typename std::remove_reference_t<            \
                       decltype(*model_ref)>::value_type> &                    \
                   model) mutable

#define SLOT [root]() mutable
