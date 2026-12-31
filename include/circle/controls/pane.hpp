#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>

#include <optional>
#include <utility>

namespace circle {

// A background with padding around its content. A single child gives the
// implicit size; with more children set the size yourself.
class CIRCLE_API pane : public control
{
public: /*properties*/
    // Follows the theme until assigned; a side set on its own wins.
    property<unit> padding;
    property<std::optional<unit>> left_padding;
    property<std::optional<unit>> top_padding;
    property<std::optional<unit>> right_padding;
    property<std::optional<unit>> bottom_padding;

private:
    item_ptr content_item_;

public:
    pane();
    const item_ptr& content_item() const noexcept { return content_item_; }
    // Children belong to content_item().
    using child_container = pane;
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
    // A pane keeps the pointer from the items below it.
    void on_event(event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

    void relayout();
    // Used while top_padding is not set.
    virtual unit default_top_padding() const { return *padding; }
    // Width needed besides the content, such as that of a title.
    virtual unit minimum_content_width() const { return 0; }

private:
    void observe_content();

    detail::theme_follower<unit> themed_padding_{padding};
    scoped_connection content_children_changed_;
    scoped_connection content_width_changed_;
    scoped_connection content_height_changed_;
};

} // namespace circle
