#include <algorithm>
#include <circle/accessibility.hpp>
#include <circle/controls/dialog.hpp>

namespace circle {

dialog::dialog()
{
    auto default_header = retain_part(make_ptr<label>());
    auto default_footer = retain_part(make_ptr<dialog_button_box>());
    focus = true;
    set_always_fits(true);
    default_header->text = BIND_EQ(title);
    default_header->elide = text::elide_right;
    default_footer->standard_buttons = BIND_EQ(standard_buttons);
    header.value_changed() += [this] {
        replace_part(previous_header_, *header);
        connect_button_boxes();
        observe_parts();
    };
    footer.value_changed() += [this] {
        replace_part(previous_footer_, *footer);
        connect_button_boxes();
        observe_parts();
    };
    header = default_header;
    footer = default_footer;
}

void dialog::observe_parts()
{
    part_size_connections_.clear();
    auto update = [this] { update_implicit_size(); };
    for (const auto& part : {*header, *footer})
    {
        if (part)
        {
            part_size_connections_.emplace_back(
                part->implicit_width.value_changed().connect(update));
            part_size_connections_.emplace_back(
                part->implicit_height.value_changed().connect(update));
            part_size_connections_.emplace_back(
                part->parent()->child_visibility_changed.connect(update));
        }
    }
    update_implicit_size();
}

void dialog::replace_part(item_ptr& previous, item_ptr next)
{
    if (previous && previous != next)
    {
        detach_part(previous);
    }
    previous = next;
    attach_part(next);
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
    const auto& part = *footer;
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

unit dialog::header_height() const
{
    const auto& top = *header;
    return top && detail::explicitly_visible(*top)
               ? std::max(resolved_theme().control_height,
                          *top->implicit_height)
               : 0;
}

unit dialog::footer_height() const
{
    const auto& bottom = *footer;
    return bottom && detail::explicitly_visible(*bottom)
               ? *bottom->implicit_height
               : 0;
}

void dialog::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto& top = *header;
    const auto& bottom = *footer;
    const auto [content_width, content_height] = content_size();
    const unit top_height = header_height();
    const unit bottom_height = footer_height();
    unit widest = content_width;
    if (top && detail::explicitly_visible(*top))
    {
        widest = std::max(widest, *top->implicit_width);
    }
    if (bottom && detail::explicitly_visible(*bottom))
    {
        widest = std::max(widest, *bottom->implicit_width);
    }
    implicit_width =
        widest + padding_of(left_padding) + padding_of(right_padding);
    implicit_height = padding_of(top_padding) + top_height +
                      (top_height > 0 ? palette.item_spacing : 0) +
                      content_height +
                      (bottom_height > 0 ? palette.item_spacing : 0) +
                      bottom_height + padding_of(bottom_padding);
    arrange();
}

void dialog::arrange()
{
    popup::arrange();
    const auto palette = resolved_theme();
    const unit left = padding_of(left_padding);
    const unit top_edge = padding_of(top_padding);
    const unit bottom_edge = padding_of(bottom_padding);
    const unit top_height = header_height();
    const unit bottom_height = footer_height();
    if (const auto top = *header)
    {
        top->x = left;
        top->y = top_edge;
        top->width = *available_width;
        top->height = top_height;
    }
    if (const auto bottom = *footer)
    {
        bottom->x = left;
        bottom->y = std::max(unit{0}, *height - bottom_edge - bottom_height);
        bottom->width = *available_width;
        bottom->height = bottom_height;
    }
    if (const auto content = *content_item)
    {
        content->y =
            top_edge + top_height + (top_height > 0 ? palette.item_spacing : 0);
        content->height = std::max(
            unit{0}, *height - *content->y - bottom_edge - bottom_height -
                         (bottom_height > 0 ? palette.item_spacing : 0));
    }
}

void dialog::describe_accessibility(accessible_description& description) const
{
    popup::describe_accessibility(description);
    description.role = accessible_role::dialog;
    description.name = *title;
}

} // namespace circle
