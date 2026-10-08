#pragma once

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
struct base_component
{
    using component_t = T;
    explicit base_component() = default;

    template <typename Tag, typename ComponentT, typename ParentT>
    auto c_get_declared_or_add(ParentT& parent)
    {
        if constexpr (circle::detail::fwd_declared<Tag>::value)
        {
            auto res = Tag::getter(static_cast<component_t&>(*this));
            parent.add(res);
            return res;
        }
        else
        {
            return parent.template add<ComponentT>();
        }
    }
};

} // namespace circle::detail

#define COMPONENT(base, name)                                                  \
    struct name : public base, public ::circle::detail::base_component<name>

#define DECLARE(component_type, name)                                          \
public:                                                                        \
    ::circle::ptr<component_type> name = ::circle::make_ptr<component_type>(); \
                                                                               \
private:                                                                       \
    struct c_##name##_tag                                                      \
    {                                                                          \
        using type = component_type;                                           \
        using tracking_type = ::circle::tracking_ptr<component_type>;          \
        static tracking_type getter(component_t& comp)                         \
        {                                                                      \
            return ::circle::tracking_ptr{comp.name};                          \
        }                                                                      \
    }

#define BODY(name)                                                             \
public:                                                                        \
    explicit name()                                                            \
    {                                                                          \
        c_body(tracking_from_this<component_t>(), *this, this->anchors);       \
    }                                                                          \
                                                                               \
private:                                                                       \
    static void c_body(::circle::tracking_ptr<component_t> root,               \
                       component_t& obj, ::circle::anchors& anchors)

#define CHILD(type, name)                                                      \
    static_assert(std::is_base_of_v<::circle::item, type>,                     \
                  "Only items can be children");                               \
    ::circle::tracking_ptr<type> name =                                        \
        root->template c_get_declared_or_add<struct c_##name##_tag, type>(     \
            obj);                                                              \
    if (auto parent = tracking_from(&obj); true)                               \
        if (type& obj = *name; true)                                           \
            if (::circle::anchors& anchors = obj.anchors; true)

#define CHILDREN(model_ref, type)                                               \
    ::circle::detail::make_repeat_builder<type>(obj, model_ref) +               \
        [root](type& obj, ::circle::property<int>& index,                       \
               ::circle::property<typename std::remove_reference_t<             \
                   decltype(model_ref)>::value_type>& model) mutable

#define SLOT [root]() mutable
