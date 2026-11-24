#include <circle/controls/scroll_area.hpp>
#include <circle/controls/text_area.hpp>

#include <algorithm>

namespace circle {

text_area::text_area() : text_control(200, true) {}

void text_area::attach_to(scroll_area& view)
{
    scroll_view_ = static_pointer_cast<scroll_area>(item::tracking_from(&view));
    auto viewport = view.flickable_item();
    width = BIND((viewport->width, viewport_width),
                 (implicit_width, natural_width), (wrap_mode, wrapping),
                 wrapping == no_wrap ? std::max(viewport_width, natural_width)
                                     : viewport_width);
    height = BIND((viewport->height, viewport_height),
                  (implicit_height, natural_height),
                  std::max(viewport_height, natural_height));
    view.content_width = BIND(
        (width, area_width), (content_width, text_width), (left_padding, left),
        (right_padding, right), (cursor_rectangle, caret),
        std::max(area_width, text_width + caret.width + left + right));
    view.implicit_width = BIND_EQ(implicit_width);
    view.implicit_height = BIND_EQ(implicit_height);

    auto repaint = [this] { redraw(); };
    scroll_view_connections_.emplace_back(
        view.content_x.value_changed().connect(repaint));
    scroll_view_connections_.emplace_back(
        view.content_y.value_changed().connect(repaint));
    scroll_view_connections_.emplace_back(
        viewport->width.value_changed().connect(repaint));
    scroll_view_connections_.emplace_back(
        viewport->height.value_changed().connect(repaint));
    cursor_rectangle.value_changed() += [this] { ensure_cursor_visible(); };
    invalidate_layout();
    refresh();
}

void text_area::publish_implicit_size(unit content_width, unit content_height)
{
    // Like the QML TextArea, whose implicit width follows its laid-out
    // content, a wrapped area in a scroll_area is as wide as its lines.
    if (scroll_view_ && *wrap_mode != no_wrap)
    {
        content_width = *this->content_width + *left_padding + *right_padding;
    }
    text_control::publish_implicit_size(content_width, content_height);
}

void text_area::ensure_cursor_visible()
{
    if (!scroll_view_)
    {
        return;
    }
    auto& view = *scroll_view_;
    const auto viewport = view.flickable_item();
    const auto caret = *cursor_rectangle;
    const auto scroll_to = [](property<unit>& offset, unit start, unit extent,
                              unit visible) {
        if (start < *offset)
        {
            offset = std::max(unit{0}, start);
        }
        else if (start + extent > *offset + visible)
        {
            offset = start + extent - visible;
        }
    };
    scroll_to(view.content_x, *x + caret.x - *left_padding,
              caret.width + *left_padding + *right_padding, *viewport->width);
    scroll_to(view.content_y, *y + caret.y - *top_padding,
              caret.height + *top_padding + *bottom_padding, *viewport->height);
}

rect text_area::background_rectangle() const
{
    if (!scroll_view_)
    {
        return text_control::background_rectangle();
    }
    const auto& view = *scroll_view_;
    const auto viewport = view.flickable_item();
    return {*view.content_x - *x, *view.content_y - *y, *viewport->width,
            *viewport->height};
}

float text_area::visible_height() const
{
    if (!scroll_view_)
    {
        return text_control::visible_height();
    }
    return static_cast<float>(*scroll_view_->flickable_item()->height -
                              *top_padding - *bottom_padding);
}

} // namespace circle
