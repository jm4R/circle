#include <circle/controls/scroll_area.hpp>
#include <circle/controls/text_area.hpp>

#include <algorithm>

namespace circle {

scroll_area::scroll_area()
    : pane{content_type<flickable>{}},
      flickable_{static_pointer_cast<flickable>(content_item())}
{
    wheel_enabled = true;
    // As in ScrollView, the inner Flickable clips, not the control itself.
    flickable_->clip = true;
    v_bar_ = item::add_internal<scroll_bar>();
    h_bar_ = item::add_internal<scroll_bar>();

    flickable_->cursor_shape = circle::cursor_shape::pointing_hand_cursor;

    // vertical scroll bar
    v_bar_->orientation = orientation::vertical;
    v_bar_->anchors.set_top(v_bar_->parent(), anchors::top);
    v_bar_->anchors.set_bottom(v_bar_->parent(), anchors::bottom);
    v_bar_->anchors.set_right(v_bar_->parent(), anchors::right);
    v_bar_->z = 10;

    // horizontal scroll bar
    h_bar_->orientation = orientation::horizontal;
    h_bar_->anchors.set_left(h_bar_->parent(), anchors::left);
    h_bar_->anchors.set_right(h_bar_->parent(), anchors::right);
    h_bar_->anchors.set_bottom(h_bar_->parent(), anchors::bottom);
    h_bar_->z = 10;

    // Like ScrollView, the content size defaults to a binding to the content
    // and reads back its effective value; assigning replaces the binding.
    content_width = BIND_EQ(flickable_->children_width);
    content_height = BIND_EQ(flickable_->children_height);
    flickable_->content_width = BIND_EQ(content_width);
    flickable_->content_height = BIND_EQ(content_height);
    // Like ScrollView, which has no background here, the implicit size is the
    // content size with padding.
    natural_width_ = BIND_EQ(content_width);
    natural_height_ = BIND_EQ(content_height);
    implicit_width = BIND((natural_width_, natural), (horizontal_padding_, pad),
                          std::max(unit{0}, natural) + pad);
    implicit_height = BIND((natural_height_, natural), (vertical_padding_, pad),
                           std::max(unit{0}, natural) + pad);

    // external content_x/content_y → flickable
    content_x.value_changed().connect([this] {
        if (!syncing_)
        {
            flickable_->content_x.set_current_value(*content_x);
        }
    });
    content_y.value_changed().connect([this] {
        if (!syncing_)
        {
            flickable_->content_y.set_current_value(*content_y);
        }
    });

    // flickable content changed (wheel, fixup, bar drag) → sync bars and
    // public properties, keeping a binding on content_x/content_y
    flickable_->content_x.value_changed().connect([this] {
        syncing_ = true;
        content_x.set_current_value(*flickable_->content_x);
        sync_scroll_bars();
        syncing_ = false;
    });
    flickable_->content_y.value_changed().connect([this] {
        syncing_ = true;
        content_y.set_current_value(*flickable_->content_y);
        sync_scroll_bars();
        syncing_ = false;
    });

    wheel_enabled.value_changed().connect(
        [this] { flickable_->owner_wheel_enabled_ = *wheel_enabled; });

    // scroll bar policy forwarding
    horizontal_scroll_bar_policy.value_changed().connect([this] {
        h_bar_->policy = *horizontal_scroll_bar_policy;
        update_bar_corner();
    });
    vertical_scroll_bar_policy.value_changed().connect([this] {
        v_bar_->policy = *vertical_scroll_bar_policy;
        update_bar_corner();
    });
    v_bar_->width.value_changed().connect([this] { update_bar_corner(); });
    h_bar_->height.value_changed().connect([this] { update_bar_corner(); });

    // scroll bar drag → flickable content
    v_bar_->position.value_changed().connect(
        [this] { apply_bar_position_to_content(); });
    h_bar_->position.value_changed().connect(
        [this] { apply_bar_position_to_content(); });

    // sync on resize
    auto sync = [this] { sync_scroll_bars(); };
    flickable_->width.value_changed().connect(sync);
    flickable_->height.value_changed().connect(sync);
    flickable_->content_width.value_changed().connect(sync);
    flickable_->content_height.value_changed().connect(sync);
    flickable_->moving.value_changed().connect([this](bool moving) {
        v_bar_->set_content_moving(moving);
        h_bar_->set_content_moving(moving);
    });
    padding = 0;
    relayout();
}

void scroll_area::adopt_content(const item_ptr& content)
{
    if (content && content->parent() == flickable_)
    {
        if (auto* area = dynamic_cast<text_area*>(content.get()))
        {
            area->attach_to(*this);
        }
    }
}

void scroll_area::own_child(ptr<item> child)
{
    const item_ptr content = child;
    item::own_child(std::move(child));
    adopt_content(content);
}

void scroll_area::insert(item_ptr child, std::size_t index)
{
    item::insert(child, index);
    adopt_content(child);
}

void scroll_area::insert_after(const item_ptr& sibling, item_ptr child)
{
    item::insert_after(sibling, child);
    adopt_content(child);
}

void scroll_area::on_event(event& ev)
{
    if (ev.type == event_type::wheel && *wheel_enabled)
    {
        flickable_->on_event(ev);
        ev.wheel.accepted = true;
        return;
    }
    pane::on_event(ev);
}

void scroll_area::draw(gfx::context) {}

void scroll_area::relayout()
{
    pane::relayout();
    const auto area = content_area();
    horizontal_padding_ = area.x + right_padding->value_or(*padding);
    vertical_padding_ = area.y + bottom_padding->value_or(*padding);
    v_bar_->anchors.top_margin = area.y;
    h_bar_->anchors.left_margin = area.x;
    update_bar_corner();
}

tracking_ptr<flickable> scroll_area::flickable_item() const
{
    return flickable_;
}

tracking_ptr<scroll_bar> scroll_area::vertical_scroll_bar() const
{
    return v_bar_;
}

tracking_ptr<scroll_bar> scroll_area::horizontal_scroll_bar() const
{
    return h_bar_;
}

void scroll_area::sync_scroll_bars()
{
    const float vw = static_cast<float>(*flickable_->width);
    const float vh = static_cast<float>(*flickable_->height);
    const float cw = static_cast<float>(*flickable_->content_width);
    const float ch = static_cast<float>(*flickable_->content_height);

    if (ch > 0.0f)
    {
        v_bar_->size = std::min(1.0f, vh / ch);
        v_bar_->position =
            (ch > vh) ? static_cast<float>(*content_y) / ch : 0.0f;
    }
    else
    {
        v_bar_->size = 1.0f;
        v_bar_->position = 0.0f;
    }

    if (cw > 0.0f)
    {
        h_bar_->size = std::min(1.0f, vw / cw);
        h_bar_->position =
            (cw > vw) ? static_cast<float>(*content_x) / cw : 0.0f;
    }
    else
    {
        h_bar_->size = 1.0f;
        h_bar_->position = 0.0f;
    }
    update_bar_corner();
}

void scroll_area::update_bar_corner()
{
    const bool both = v_bar_->shown() && h_bar_->shown();
    v_bar_->anchors.bottom_margin = std::max(bottom_padding->value_or(*padding),
                                             both ? *h_bar_->height : unit{0});
    h_bar_->anchors.right_margin = std::max(right_padding->value_or(*padding),
                                            both ? *v_bar_->width : unit{0});
}

void scroll_area::apply_bar_position_to_content()
{
    if (syncing_)
    {
        return;
    }

    const float ch = static_cast<float>(*flickable_->content_height);
    const float vh = static_cast<float>(*flickable_->height);
    if (ch > vh)
    {
        flickable_->content_y.set_current_value(
            static_cast<unit>(*v_bar_->position * ch));
    }

    const float cw = static_cast<float>(*flickable_->content_width);
    const float vw = static_cast<float>(*flickable_->width);
    if (cw > vw)
    {
        flickable_->content_x.set_current_value(
            static_cast<unit>(*h_bar_->position * cw));
    }
}

} // namespace circle
