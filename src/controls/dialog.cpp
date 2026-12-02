#include <algorithm>
#include <circle/accessibility.hpp>
#include <circle/controls/dialog.hpp>

namespace circle {

dialog::dialog()
    : header_owner_{make_ptr<label>()},
      content_owner_{make_ptr<item>()},
      footer_owner_{make_ptr<dialog_button_box>()}
{
    header_owner_->text = BIND_EQ(title);
    footer_owner_->standard_buttons = BIND_EQ(standard_buttons);
    header = item::tracking_from(header_owner_.get());
    footer = item::tracking_from(footer_owner_.get());
    content_item = item::tracking_from(content_owner_.get());
    replace_part(previous_header_, *header);
    replace_part(previous_footer_, *footer);
    replace_part(previous_content_, *content_item);
    header.value_changed() += [this] {
        replace_part(previous_header_, *header);
        connect_button_boxes();
        relayout();
    };
    footer.value_changed() += [this] {
        replace_part(previous_footer_, *footer);
        connect_button_boxes();
        relayout();
    };
    content_item.value_changed() += [this] {
        replace_part(previous_content_, *content_item);
        relayout();
    };
    width.value_changed() += [this] { relayout(); };
    height.value_changed() += [this] { relayout(); };
    standard_buttons.value_changed() += [this] { relayout(); };
    footer_owner_->implicit_height.value_changed() += [this] { relayout(); };
    dialog::update_implicit_size();
    connect_button_boxes();
    relayout();
}

void dialog::replace_part(item_ptr& previous, item_ptr next)
{
    if (previous && previous != next && previous->parent.get() == this)
    {
        detach_child(previous);
    }
    previous = next;
    if (next)
    {
        add(next);
    }
}

void dialog::connect_button_boxes()
{
    button_connections_.clear();
    for (auto part : {*header, *footer})
    {
        if (auto* box = dynamic_cast<dialog_button_box*>(part.get()))
        {
            button_connections_.emplace_back(
                box->accepted.connect([this] { accept(); }));
            button_connections_.emplace_back(
                box->rejected.connect([this] { reject(); }));
            button_connections_.emplace_back(
                box->applied.connect([this] { applied(); }));
            button_connections_.emplace_back(
                box->discarded.connect([this] { discarded(); }));
            button_connections_.emplace_back(
                box->help_requested.connect([this] { help_requested(); }));
            button_connections_.emplace_back(
                box->reset.connect([this] { reset(); }));
        }
    }
}

tracking_ptr<button> dialog::standard_button(standard_button_t value) const
{
    const auto part = *footer;
    const auto* box = dynamic_cast<const dialog_button_box*>(part.get());
    return box ? box->standard_button(value) : tracking_ptr<button>{};
}

void dialog::accept()
{
    done(accepted_result);
}
void dialog::reject()
{
    done(rejected_result);
}

void dialog::dismiss()
{
    reject();
}

void dialog::done(int value)
{
    result = value;
    auto self = item::tracking_from(this);
    if (value == accepted_result)
    {
        accepted();
    }
    else if (value == rejected_result)
    {
        rejected();
    }
    if (self)
    {
        popup::close();
    }
}

void dialog::update_implicit_size()
{
    implicit_width = 360;
    implicit_height = 220;
}

void dialog::on_theme_changed()
{
    popup::on_theme_changed();
    relayout();
}

void dialog::relayout()
{
    const auto palette = resolved_theme();
    const unit padding = palette.horizontal_padding;
    auto top = *header;
    auto bottom = *footer;
    auto content = *content_item;
    const unit header_height =
        top && top->visible
            ? std::max(palette.control_height, *top->implicit_height)
            : 0;
    const unit footer_height =
        bottom && bottom->visible ? *bottom->implicit_height : 0;
    if (top)
    {
        top->x = padding;
        top->y = padding;
        top->width = std::max(0.f, *width - padding * 2);
        top->height = header_height;
    }
    if (bottom)
    {
        bottom->x = padding;
        bottom->y = std::max(0.f, *height - padding - footer_height);
        bottom->width = std::max(0.f, *width - padding * 2);
        bottom->height = footer_height;
    }
    if (content)
    {
        content->x = padding;
        content->y = padding + header_height +
                     (header_height > 0 ? palette.item_spacing : 0);
        content->width = std::max(0.f, *width - padding * 2);
        content->height =
            std::max(0.f, *height - *content->y - padding - footer_height -
                              (footer_height > 0 ? palette.item_spacing : 0));
    }
}
void dialog::describe_accessibility(accessible_description& description) const
{
    popup::describe_accessibility(description);
    description.role = accessible_role::dialog;
    description.name = *title;
}

} // namespace circle
