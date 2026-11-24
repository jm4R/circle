#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/text_control.hpp>

#include <vector>

namespace circle {

class scroll_area;

// Themed multi-line text control. Like QML TextArea, it is a text_edit and
// exposes the complete TextEdit surface directly.
//
// Added as scroll_area content, it behaves like a TextArea in a QML
// ScrollView: it fills the viewport width (and grows wider without
// wrapping), is at least as tall as the viewport, keeps the cursor visible,
// and paints its background over the viewport instead of scrolling it.
class CIRCLE_API text_area : public detail::text_control<text_edit>
{
public:
    text_area();

protected:
    rect background_rectangle() const override;
    float visible_height() const override;
    void publish_implicit_size(unit content_width,
                               unit content_height) override;

private:
    friend class scroll_area;

    void attach_to(scroll_area& view);
    void ensure_cursor_visible();

    tracking_ptr<scroll_area> scroll_view_;
    std::vector<scoped_connection> scroll_view_connections_;
};

} // namespace circle
