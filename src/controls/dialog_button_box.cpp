#include <algorithm>
#include <circle/controls/dialog_button_box.hpp>

namespace circle {
namespace {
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
    return found == buttons_.end() ? tracking_ptr<button>{}
                                   : tracking_ptr<button>{found->second};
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
        if (!(*standard_buttons & it->first))
        {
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
        auto button = make_ptr<circle::button>();
        button->text = info.text;
        auto self = item::tracking_from(this);
        auto child = item::tracking_from(button.get());
        button->clicked += [self, child, flag = info.flag]() mutable {
            if (!self || !child)
            {
                return;
            }
            self->clicked(child.get());
            if (!self)
            {
                return;
            }
            switch (button_role(flag))
            {
            case accept_role:
            case yes_role:
                self->accepted();
                break;
            case reject_role:
            case no_role:
                self->rejected();
                break;
            case destructive_role:
                self->discarded();
                break;
            case apply_role:
                self->applied();
                break;
            case help_role:
                self->help_requested();
                break;
            case reset_role:
                self->reset();
                break;
            default:
                break;
            }
        };
        add(child);
        buttons_[info.flag] = std::move(button);
    }
    relayout();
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
    for (auto& [flag, button] : buttons_)
    {
        natural_width +=
            std::max(72.f, *button->implicit_width) + palette.item_spacing;
    }
    implicit_width =
        buttons_.empty() ? 0.f : natural_width - palette.item_spacing;
    implicit_height = buttons_.empty() ? 0.f : palette.control_height;
    unit right = *width;
    for (auto& [flag, button] : buttons_)
    {
        button->width = std::max(72.f, *button->implicit_width);
        button->height = palette.control_height;
        button->x = right - *button->width;
        button->y = 0;
        right = *button->x - palette.item_spacing;
    }
    arranging_ = false;
}

void dialog_button_box::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}
} // namespace circle
