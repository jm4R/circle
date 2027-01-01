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
    item& child_host() override { return *content_item_; }

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    // For a pane with a content item of another type.
    template <typename T>
    struct content_type
    {
    };
    template <typename T>
    explicit pane(content_type<T>) : content_item_{add_internal<T>()}
    {
        initialize();
    }

    void draw(gfx::context ctx) override;
    // A pane keeps the pointer from the items below it.
    void on_event(event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

    // Places the content item inside the padding.
    virtual void relayout();
    // Used while top_padding is not set.
    virtual unit default_top_padding() const { return *padding; }
    // Width needed besides the content, such as that of a title.
    virtual unit minimum_content_width() const { return 0; }
    // Height of the background, which the implicit height never goes below.
    virtual unit background_height() const { return 0; }
    rect content_area() const;

private:
    void initialize();
    void observe_content();

    detail::theme_follower<unit> themed_padding_{padding};
    scoped_connection content_children_changed_;
    scoped_connection content_width_changed_;
    scoped_connection content_height_changed_;
};

} // namespace circle
