#include <algorithm>
#include <circle/accessibility.hpp>
#include <circle/controls/dialog.hpp>

namespace circle {

dialog::dialog()
{
    auto default_header = retain_item(make_ptr<label>());
    default_content_ = retain_item(make_ptr<item>());
    auto default_footer = retain_item(make_ptr<dialog_button_box>());
    default_header->text = BIND_EQ(title);
    default_footer->standard_buttons = BIND_EQ(standard_buttons);
    header = default_header;
    footer = default_footer;
    content_item = default_content_;
    replace_part(previous_header_, *header);
    replace_part(previous_footer_, *footer);
    replace_part(previous_content_, *content_item);
    header.value_changed() += [this] {
        replace_part(previous_header_, *header);
        connect_button_boxes();
        observe_parts();
        relayout();
    };
    footer.value_changed() += [this] {
        replace_part(previous_footer_, *footer);
        connect_button_boxes();
        observe_parts();
        relayout();
    };
    content_item.value_changed() += [this] {
        replace_part(previous_content_, *content_item);
        observe_parts();
        relayout();
    };
    default_content_changed_ =
        default_content_->children_changed.connect([this] { observe_parts(); });
    width.value_changed() += [this] { relayout(); };
    height.value_changed() += [this] { relayout(); };
    standard_buttons.value_changed() += [this] { relayout(); };
    default_footer_height_changed_ =
        default_footer->implicit_height.value_changed().connect(
            [this] { relayout(); });
    connect_button_boxes();
    observe_parts();
    relayout();
}

void dialog::observe_parts()
{
    part_size_connections_.clear();
    auto observe = [this](item* part) {
        if (!part)
        {
            return;
        }
        auto update = [this] { update_implicit_size(); };
        part_size_connections_.emplace_back(
            part->implicit_width.value_changed().connect(update));
        part_size_connections_.emplace_back(
            part->implicit_height.value_changed().connect(update));
        part_size_connections_.emplace_back(
            part->visible.value_changed().connect(update));
    };
    const auto& top = *header;
    const auto& bottom = *footer;
    const auto& content = *content_item;
    observe(top.get());
    observe(bottom.get());
    observe(content.get());
    // Like a QML Popup, a single child of the default content item provides
    // the content size.
    const auto& children = default_content_->children();
    if (content == default_content_ && children.size() == 1)
    {
        const auto& single_child = children.front();
        observe(single_child.get());
    }
    update_implicit_size();
}

void dialog::replace_part(item_ptr& previous, item_ptr next)
{
    if (previous && previous != next && previous->parent().get() == this)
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
    return top && top->visible ? std::max(resolved_theme().control_height,
                                          *top->implicit_height)
                               : 0;
}

unit dialog::footer_height() const
{
    const auto& bottom = *footer;
    return bottom && bottom->visible ? *bottom->implicit_height : 0;
}

void dialog::update_implicit_size()
{
    // The constructor of the popup base calls this before the parts exist.
    if (!default_content_)
    {
        return;
    }
    const auto palette = resolved_theme();
    const unit padding = palette.horizontal_padding;
    const auto& top = *header;
    const auto& bottom = *footer;
    const auto& content = *content_item;
    unit content_width{};
    unit content_height{};
    if (content)
    {
        content_width = *content->implicit_width;
        content_height = *content->implicit_height;
        const auto& children = default_content_->children();
        if (content == default_content_ && children.size() == 1)
        {
            content_width = *children.front()->implicit_width;
            content_height = *children.front()->implicit_height;
        }
    }
    const unit top_height = header_height();
    const unit bottom_height = footer_height();
    unit widest = content_width;
    if (top && top->visible)
    {
        widest = std::max(widest, *top->implicit_width);
    }
    if (bottom && bottom->visible)
    {
        widest = std::max(widest, *bottom->implicit_width);
    }
    implicit_width = widest + padding * 2;
    implicit_height =
        padding * 2 + top_height + (top_height > 0 ? palette.item_spacing : 0) +
        content_height + (bottom_height > 0 ? palette.item_spacing : 0) +
        bottom_height;
}

void dialog::on_theme_changed()
{
    popup::on_theme_changed();
    update_implicit_size();
    relayout();
}

void dialog::relayout()
{
    const auto palette = resolved_theme();
    const unit padding = palette.horizontal_padding;
    auto top = *header;
    auto bottom = *footer;
    auto content = *content_item;
    const unit header_height = this->header_height();
    const unit footer_height = this->footer_height();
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
