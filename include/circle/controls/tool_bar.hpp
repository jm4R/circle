#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {

// Like a QML Pane: content_item() fills the bar, and a single child (usually a
// row_layout) provides the implicit size.
class CIRCLE_API tool_bar : public control
{
public:
    enum position_t
    {
        header,
        footer
    };

public: /*properties*/
    property<position_t> position{header};

private:
    item_ptr content_item_;

public:
    tool_bar();
    const item_ptr& content_item() const noexcept { return content_item_; }
    // Children belong to content_item().
    using child_container = tool_bar;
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

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;

private:
    void observe_content();

    scoped_connection content_children_changed_;
    scoped_connection content_width_changed_;
    scoped_connection content_height_changed_;
};

} // namespace circle
