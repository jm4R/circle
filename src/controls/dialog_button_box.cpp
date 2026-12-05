#include <circle/controls/dialog_button_box.hpp>

#include <algorithm>
#include <map>

namespace circle {
namespace {
struct button_membership
{
    scoped_connection clicked;
    scoped_connection implicit_width_changed;
    scoped_connection implicit_height_changed;
};

struct observed_buttons : attached_object
{
    std::map<item*, button_membership> entries;
};

struct button_info
{
    standard_button_constants::standard_button_t flag;
    const char* text;
};
constexpr button_info standard_buttons[] = {
    {standard_button_constants::ok, "OK"},
    {standard_button_constants::save, "Save"},
    {standard_button_constants::save_all, "Save All"},
    {standard_button_constants::open_button, "Open"},
    {standard_button_constants::yes, "Yes"},
    {standard_button_constants::yes_to_all, "Yes to All"},
    {standard_button_constants::no, "No"},
    {standard_button_constants::no_to_all, "No to All"},
    {standard_button_constants::abort, "Abort"},
    {standard_button_constants::retry, "Retry"},
    {standard_button_constants::ignore, "Ignore"},
    {standard_button_constants::close_button, "Close"},
    {standard_button_constants::cancel, "Cancel"},
    {standard_button_constants::discard, "Discard"},
    {standard_button_constants::help, "Help"},
    {standard_button_constants::apply, "Apply"},
    {standard_button_constants::reset_button, "Reset"},
    {standard_button_constants::restore_defaults, "Restore Defaults"}};
} // namespace

dialog_button_box::dialog_button_box()
{
    standard_buttons.value_changed() += [this] { rebuild(); };
    width.value_changed() += [this] { relayout(); };
    height.value_changed() += [this] { relayout(); };
    rebuild();
}

tracking_ptr<button>
    dialog_button_box::standard_button(standard_button_t value) const
{
    const auto found = buttons_.find(value);
    return found == buttons_.end() ? tracking_ptr<button>{} : found->second;
}

dialog_button_box::button_role_t
    dialog_button_box::button_role(standard_button_t value)
{
    switch (value)
    {
    case ok:
    case save:
    case save_all:
    case open_button:
    case retry:
    case ignore:
        return accept_role;
    case cancel:
    case close_button:
    case abort:
        return reject_role;
    case yes:
    case yes_to_all:
        return yes_role;
    case no:
    case no_to_all:
        return no_role;
    case discard:
        return destructive_role;
    case help:
        return help_role;
    case apply:
        return apply_role;
    case reset_button:
    case restore_defaults:
        return reset_role;
    default:
        return invalid_role;
    }
}

void dialog_button_box::rebuild()
{
    for (auto it = buttons_.begin(); it != buttons_.end();)
    {
        if (!(*standard_buttons & it->first) || !it->second)
        {
            if (it->second)
            {
                remove_item(item::tracking_from(it->second.get()));
            }
            it = buttons_.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (const auto& info : circle::standard_buttons)
    {
        if (!(*standard_buttons & info.flag) || buttons_.count(info.flag))
        {
            continue;
        }
        int position = 0;
        for (const auto& [flag, existing] : buttons_)
        {
            position += flag < info.flag ? 1 : 0;
        }
        auto created = make_ptr<circle::button>();
        created->text = info.text;
        created->attached<dialog_button_box_attached>().button_role =
            button_role(info.flag);
        auto tracked = static_pointer_cast<circle::button>(
            item::tracking_from(created.get()));
        buttons_[info.flag] = tracked;
        insert_owned(position, std::move(created));
    }
    relayout();
}

void dialog_button_box::content_added(item& content)
{
    auto* clicked_button = dynamic_cast<abstract_button*>(&content);
    if (!clicked_button)
    {
        return;
    }
    auto& membership = attached<observed_buttons>().entries[&content];
    membership.clicked = clicked_button->clicked.connect(
        [self = item::tracking_from(this),
         child = item::tracking_from(clicked_button)]() mutable {
            auto* box = static_cast<dialog_button_box*>(self.get());
            if (!box || !child || box->index_of(child.get()) < 0)
            {
                return;
            }
            auto* source = static_cast<abstract_button*>(child.get());
            const auto role =
                *source->attached<dialog_button_box_attached>().button_role;
            box->clicked(source);
            if (self)
            {
                box->emit_role(role);
            }
        });
    auto relayout_box = [self = item::tracking_from(this)]() mutable {
        if (self)
        {
            static_cast<dialog_button_box*>(self.get())->relayout();
        }
    };
    membership.implicit_width_changed =
        content.implicit_width.value_changed().connect(relayout_box);
    membership.implicit_height_changed =
        content.implicit_height.value_changed().connect(relayout_box);
}

void dialog_button_box::content_changed()
{
    auto& entries = attached<observed_buttons>().entries;
    for (auto membership = entries.begin(); membership != entries.end();)
    {
        if (index_of(membership->first) < 0)
        {
            membership = entries.erase(membership);
        }
        else
        {
            ++membership;
        }
    }
    relayout();
}

void dialog_button_box::emit_role(button_role_t role)
{
    switch (role)
    {
    case accept_role:
    case yes_role:
        accepted();
        break;
    case reject_role:
    case no_role:
        rejected();
        break;
    case destructive_role:
        discarded();
        break;
    case apply_role:
        applied();
        break;
    case help_role:
        help_requested();
        break;
    case reset_role:
        reset();
        break;
    default:
        break;
    }
}

void dialog_button_box::relayout()
{
    if (arranging_)
    {
        return;
    }
    arranging_ = true;
    const auto palette = resolved_theme();
    unit natural_width{};
    // Like the content height of a Qt Quick DialogButtonBox, the tallest
    // button sets the height of every button.
    unit button_height = palette.control_height;
    for (int i = 0; i < *count; ++i)
    {
        natural_width +=
            std::max(72.f, *item_at(i)->implicit_width) + palette.item_spacing;
        button_height = std::max(button_height, *item_at(i)->implicit_height);
    }
    implicit_width = *count == 0 ? 0.f : natural_width - palette.item_spacing;
    implicit_height = *count == 0 ? 0.f : button_height;
    // Right-aligned buttons that do not fit start at the left edge and
    // overflow to the right.
    unit right = std::max(*width, *implicit_width);
    for (int i = 0; i < *count; ++i)
    {
        auto entry = item_at(i);
        entry->width = std::max(72.f, *entry->implicit_width);
        entry->height = button_height;
        entry->x = right - *entry->width;
        entry->y = 0;
        right = *entry->x - palette.item_spacing;
    }
    arranging_ = false;
}

void dialog_button_box::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}
} // namespace circle
