#pragma once

#include <circle/anchors.hpp>
#include <circle/object.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/utils/gfx.hpp>

namespace circle {

class item;
using item_ptr = tracking_ptr<item>;

class item : public object
{
public: /*properties*/
    item_ptr parent;
    property<unit> x;
    property<unit> y;
    property<unit> width;
    property<unit> height;
    property<int> z{0};
    property<bool> visible{true};
    property<bool> enabled{true};
    property<bool> clip{false};
    property<bool> focus;
    property<std::string> cursor{"default"};
    property<unit> children_width{0};
    property<unit> children_height{0};
    circle::anchors anchors;

public: /*signals*/
    signal<key_event&> key_pressed;
    signal<key_event&> key_released;

public:
    item();
    ~item() override;

    void add(item_ptr child);
    void insert(item_ptr child, std::size_t index);
    virtual circle::window* window();

    template <typename T>
    tracking_ptr<T> add()
    {
        auto ptr = make_ptr<T>();
        add(ptr);
        owning_items_.emplace_back(std::move(ptr));
        return static_pointer_cast<T>(tracking_ptr{owning_items_.back()});
    }

    std::vector<item_ptr>& children() { return children_; }

    virtual void render(gfx::context& ctx);

    // Applies a pending positioning pass if one was requested. Call this
    // before reading child geometry that must be up to date.
    void ensure_positioned();

    bool contains_point(float abs_x, float abs_y) const;
    virtual bool is_mouse_target() const;
    item* find_mouse_target(float abs_x, float abs_y);

protected:
    virtual void draw(gfx::context ctx);
    virtual void invalidate();

    // Positions this item's children. Positioners such as row and column
    // override it. Must be idempotent - it is re-run on every change.
    virtual void reposition() {}

    // Requests a deferred positioning pass. Used when running reposition()
    // immediately would be unsafe, e.g. while a child is being destroyed.
    void mark_positioning_dirty();

    void redraw();

protected:
    unit render_x() const
    {
        if (parent)
        {
            return parent->render_x() + x;
        }
        else
        {
            return x;
        }
    }

    unit render_y() const
    {
        if (parent)
        {
            return parent->render_y() + y;
        }
        else
        {
            return y;
        }
    }

    template <typename... T>
    void redraw_on(const property<T>&... properties)
    {
        auto on_change = [this] {
            invalidate();
            redraw();
        };
        auto f = [&](const auto& p) { p.value_changed() += on_change; };
        (f(properties), ...);
    }

protected:
    void cleanup_children();

private:
    std::vector<ptr<item>> owning_items_;
    std::vector<item_ptr> children_;
    bool children_dirty_{false};
    bool positioning_dirty_{false};

    void recalculate_children_rect();
};

class window_content_item : public item
{
public:
    window_content_item(circle::window& win) : window_{win} {}

    circle::window* window() override { return &window_; }

private:
    circle::window& window_;
};

} // namespace circle