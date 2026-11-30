#pragma once

#include <circle/reactive/bind.hpp>
#include <circle/reactive/property.hpp>

#include <tuple>
#include <type_traits>
#include <utility>

namespace circle {

template <typename T>
class read_only_property;

namespace detail {
template <typename T>
class read_only_property_signal
{
public:
    explicit read_only_property_signal(const signal<property<T>&>& source)
        : source_{source}
    {
    }

    template <typename F, typename... Args>
    connection connect(F&& callback, Args... args) const
    {
        return source_.connect(
            [callback = std::forward<F>(callback),
             arguments = std::make_tuple(std::move(args)...)](
                const property<T>& source) mutable {
                const read_only_property<T> view{source};
                std::apply(
                    [&](auto&... arguments) {
                        detail::invoke(callback, arguments..., view);
                    },
                    arguments);
            });
    }

    template <typename F>
    connection operator+=(F&& callback) const
    {
        return connect(std::forward<F>(callback));
    }

private:
    const signal<property<T>&>& source_;
};
} // namespace detail

template <typename T>
struct is_any_signal<detail::read_only_property_signal<T>> : std::true_type
{
};

template <typename T>
class read_only_property
{
public:
    using value_type = T;

    explicit constexpr read_only_property(const property<T>& source) noexcept
        : source_{&source}
    {
    }
    read_only_property(property<T>&&) = delete;
    read_only_property(const property<T>&&) = delete;
    read_only_property(const read_only_property&) = default;
    read_only_property& operator=(const read_only_property&) = delete;

    constexpr const T& get() const noexcept { return source_->get(); }
    constexpr const T& operator*() const noexcept { return get(); }
    constexpr const T* operator->() const noexcept { return &get(); }
    constexpr operator const T&() const noexcept { return get(); }

    auto value_changing() const
    {
        return detail::read_only_property_signal<T>{source_->value_changing()};
    }
    auto value_changed() const
    {
        return detail::read_only_property_signal<T>{source_->value_changed()};
    }
    auto before_destroyed() const
    {
        return detail::read_only_property_signal<T>{
            source_->before_destroyed()};
    }

    template <typename F, typename... Args>
    connection connect(F&& callback, Args... args) const
    {
        auto slot = [callback = std::forward<F>(callback),
                     arguments = std::make_tuple(std::move(args)...)](
                        const read_only_property& value) mutable {
            std::apply(
                [&](auto&... arguments) {
                    detail::invoke(callback, arguments..., value);
                },
                arguments);
        };
        property_ref<T> source{*source_};
        bool alive = true;
        scoped_connection destruction =
            source.before_destroyed().connect([&] { alive = false; });
        slot(*this);
        if (!alive)
        {
            return {};
        }
        return detail::read_only_property_signal<T>{source.value_changed()}
            .connect(std::move(slot));
    }

    template <typename F>
    void operator|=(F&& callback) const
    {
        connect(std::forward<F>(callback));
    }

    friend constexpr bool operator==(const read_only_property& left,
                                     const read_only_property& right)
    {
        return left.get() == right.get();
    }
    template <typename U,
              std::enable_if_t<std::is_convertible_v<const U&, T>, int> = 0>
    friend constexpr bool operator==(const read_only_property& left,
                                     const U& right)
    {
        return left.get() == right;
    }
    template <typename U,
              std::enable_if_t<std::is_convertible_v<const U&, T>, int> = 0>
    friend constexpr bool operator==(const U& left,
                                     const read_only_property& right)
    {
        return left == right.get();
    }
    friend constexpr bool operator!=(const read_only_property& left,
                                     const read_only_property& right)
    {
        return !(left == right);
    }
    template <typename U,
              std::enable_if_t<std::is_convertible_v<const U&, T>, int> = 0>
    friend constexpr bool operator!=(const read_only_property& left,
                                     const U& right)
    {
        return !(left == right);
    }
    template <typename U,
              std::enable_if_t<std::is_convertible_v<const U&, T>, int> = 0>
    friend constexpr bool operator!=(const U& left,
                                     const read_only_property& right)
    {
        return !(left == right);
    }

private:
    const property<T>* source_;
    friend struct detail::deref_impl<read_only_property<T>>;
};

namespace detail {
template <typename T>
struct deref_impl<read_only_property<T>>
{
    explicit deref_impl(const read_only_property<T>& source)
        : source_{*source.source_}
    {
    }
    operator const T&() { return *source_; }
    property_ref<T> source_;
};
} // namespace detail

} // namespace circle
