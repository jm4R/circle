#include <circle/accessibility.hpp>
#include <circle/controls/menu.hpp>

#include "private/mnemonic.hpp"

#include <algorithm>

namespace circle {

menu::menu()
{
    implicit_width = 160;
    implicit_height = 0;

    // Like Qt Quick's Menu, an opened menu has no current item until the
    // keyboard or the pointer picks one.
    opened.value_changed().connect([this](bool value) {
        if (!value)
        {
            return;
        }
        for (auto& entry : items_)
        {
            if (entry)
            {
                entry->focus = false;
            }
        }
    });
    key_pressed.connect_own([this](key_event& ev) {
        if (ev.key == key_code::down || ev.key == key_code::up)
        {
            focus_next(ev.key == key_code::down ? 1 : -1);
            ev.accepted = true;
            return;
        }
        const auto modifiers = key_modifiers::control | key_modifiers::meta;
        if ((ev.modifiers & modifiers) != key_modifiers::none)
        {
            return;
        }
        // Inside an open menu, mnemonics work without Alt, as in Qt.
        const auto key =
            detail::mnemonic_key_of(static_cast<std::uint32_t>(ev.key));
        for (auto& entry : items_)
        {
            if (key != 0 && entry && entry->enabled &&
                entry->mnemonic_key() == key)
            {
                entry->activate_mnemonic();
                ev.accepted = true;
                return;
            }
        }
    });
}

tracking_ptr<menu_item> menu::add_item(std::string value)
{
    auto result = add<menu_item>();
    items_.push_back(result);
    result->text = std::move(value);
    result->width = BIND_EQ(width);
    result->clicked.connect([this, weak = item::tracking_from(result.get())] {
        for (std::size_t i = 0; i < items_.size(); ++i)
        {
            if (items_[i].get() == weak.get())
            {
                items_[i]->triggered();
                close();
                return;
            }
        }
    });
    result->implicit_width.value_changed().connect([this] { relayout(); });
    relayout();
    return result;
}

tracking_ptr<menu_item> menu::item_at(int index) const
{
    if (index < 0 || index >= count())
        return {};
    return items_[static_cast<std::size_t>(index)];
}

void menu::draw(gfx::context ctx)
{
    popup::draw(ctx);
}

void menu::on_theme_changed()
{
    popup::on_theme_changed();
    relayout();
}

void menu::relayout()
{
    const auto palette = resolved_theme();
    unit widest = 120;
    for (const auto& entry : items_)
    {
        if (entry)
            widest = std::max(widest, *entry->implicit_width);
    }
    implicit_width = widest;
    implicit_height = count() * palette.popup_item_height;

    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        if (!items_[i])
            continue;
        items_[i]->x = 0;
        items_[i]->y = static_cast<unit>(i) * palette.popup_item_height;
        items_[i]->height = palette.popup_item_height;
    }
}

void menu::focus_next(int direction)
{
    int current = -1;
    for (int i = 0; i < count(); ++i)
    {
        if (items_[static_cast<std::size_t>(i)] &&
            items_[static_cast<std::size_t>(i)]->focus)
        {
            current = i;
            break;
        }
    }
    if (current < 0 && direction < 0)
    {
        return;
    }
    for (int candidate_index = current + direction;
         candidate_index >= 0 && candidate_index < count();
         candidate_index += direction)
    {
        auto candidate = items_[static_cast<std::size_t>(candidate_index)];
        if (candidate && candidate->enabled)
        {
            for (auto& entry : items_)
            {
                if (entry && entry.get() != candidate.get())
                    entry->focus = false;
            }
            candidate->focus = true;
            return;
        }
    }
}

void menu::describe_accessibility(accessible_description& description) const
{
    popup::describe_accessibility(description);
    description.role = accessible_role::popup_menu;
}

} // namespace circle
