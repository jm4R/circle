#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/component.hpp>

namespace circle {

class CIRCLE_API loader : public circle::item
{
public:
    enum status_t
    {
        null,
        ready,
        loading,
        error
    };

private:
    property<item_ptr> item_;
    property<status_t> status_{null};
    property<float> progress_{0};

public:
    property<bool> active{true};
    property<bool> asynchronous{false};
    property<tracking_ptr<component>> source_component;
    const read_only_property<item_ptr> item{item_};
    const read_only_property<status_t> status{status_};
    const read_only_property<float> progress{progress_};
    signal<> loaded;

    loader();
    ~loader() override;

    template <typename T, typename Setup>
    void set_component(Setup setup)
    {
        auto next = make_ptr<component>([setup = std::move(setup)]() mutable {
            auto value = make_ptr<T>();
            setup(*value);
            return ptr<circle::item>{std::move(value)};
        });
        auto source = object::tracking_from(next.get());
        auto previous = std::move(component_owner_);
        component_owner_ = std::move(next);
        source_component = source;
    }

    template <typename T>
    void set_component()
    {
        set_component<T>([](T&) {});
    }

protected:
    void polish() override;

private:
    void reload();
    void instantiate();
    void update_size(bool loader_geometry_changed = false);
    ptr<circle::item> item_owner_;
    ptr<component> component_owner_;
    scoped_connection source_destroyed_;
    std::size_t generation_{};
    bool loading_{};
    bool updating_size_{};
    bool width_explicit_{};
    bool height_explicit_{};
    bool geometry_update_pending_{};
    bool destroying_{};
};
} // namespace circle
