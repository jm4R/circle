#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {

class CIRCLE_API group_box : public control
{
public: /*properties*/
    property<std::string> title;

private:
    item_ptr content_item_;

public:
    group_box();
    const item_ptr& content_item() const noexcept { return content_item_; }
    // Children belong to content_item().
    using child_container = group_box;
    item& child_host() const { return *content_item_; }
    template <typename T>
    tracking_ptr<T> add()
    {
        return child_host().template add<T>();
    }
    void add(item_ptr child) { child_host().add(std::move(child)); }
    void insert(item_ptr child, std::size_t index)
    {
        child_host().insert(std::move(child), index);
    }
    void insert_after(const item_ptr& sibling, item_ptr child)
    {
        child_host().insert_after(sibling, std::move(child));
    }

    void describe_accessibility(
        accessible_description& description) const override;

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void relayout();
    void observe_content();
    unit title_height() const;
    unit content_top() const;

    scoped_connection content_children_changed_;
    scoped_connection content_width_changed_;
    scoped_connection content_height_changed_;
};

} // namespace circle
