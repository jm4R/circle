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
