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
    if constexpr (requires { value.anchors; })
    {
        return (value.anchors);
    }
    else
    {
        return no_anchors{};
    }
}

// True for a type that overrides item::child_host() or is a popup.
template <typename T>
constexpr bool has_own_child_host = requires {
    &T::child_host;
    requires !std::is_same_v<decltype(&T::child_host),
                             ::circle::item& (::circle::item::*)()>;
};

// The item that receives children declared inside a value, with the type of the
// value where that is the value itself.
template <typename T>
decltype(auto) child_host_of(T& value)
{
    if constexpr (has_own_child_host<T>)
    {
        return value.child_host();
    }
    else
    {
        return (value);
    }
}

// The class whose add() takes children declared inside a value: item, or the
// class named by popups and menu bars, which also take a menu. Naming the class
// keeps a child called add from hiding the function.
template <typename T>
decltype(auto) child_container_of(T& value)
{
    if constexpr (requires { typename T::child_container; })
    {
        return static_cast<typename T::child_container&>(value);
    }
    else
    {
        return static_cast<::circle::item&>(value);
    }
}

template <typename Tag, typename ComponentT, typename RootT, typename ParentT>
auto c_get_declared_or_add(RootT& root, ParentT& parent)
{
    auto& container = child_container_of(parent);
    if constexpr (circle::detail::fwd_declared<Tag>::value)
    {
        auto& declared = Tag::slot(root);
        ::circle::item& host = child_host_of(parent);
        if (!declared)
        {
            declared = ::circle::detail::make_child_object<ComponentT>(host);
        }
        if constexpr (requires {
                          container.add(::circle::tracking_ptr{declared});
                      })
        {
            container.add(::circle::tracking_ptr{declared});
        }
        else
        {
            set_object_parent(::circle::tracking_ptr{declared}, host);
        }
        return ::circle::tracking_ptr{declared};
    }
    else
    {
        return container.template add<ComponentT>();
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
                       auto& anchors)

#define CHILD(type, name)                                                      \
    static_assert(std::is_base_of_v<::circle::object, type>,                   \
                  "Only objects can be children");                             \
    ::circle::tracking_ptr<type> name =                                        \
        ::circle::detail::c_get_declared_or_add<struct c_##name##_tag, type>(  \
            *root, obj);                                                       \
    if (auto parent = ::circle::item::tracking_from(                           \
            &::circle::detail::child_host_of(obj));                            \
        true)                                                                  \
        if (type& obj = *name; true)                                           \
            if (auto&& anchors = ::circle::detail::anchors_of(obj); true)

#define CHILDREN(model_ref, type)                                              \
    ::circle::detail::make_repeat_builder<type>(                               \
        obj, ::circle::detail::child_host_of(obj), model_ref) +                \
        [root](type & obj, ::circle::property<int> & index,                    \
               ::circle::property<typename std::remove_reference_t<            \
                       decltype(*model_ref)>::value_type> &                    \
                   model) mutable

#define SLOT [root]() mutable
