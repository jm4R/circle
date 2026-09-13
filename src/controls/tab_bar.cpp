#include <circle/controls/tab_bar.hpp>

#include <SDL3/SDL_keycode.h>

#include <algorithm>

namespace circle {

tab_bar::tab_bar()
{
    cursor = "default";
    current_index.value_changed().connect([this] {
        repair_index();
        synchronize_tabs();
    });
    spacing.value_changed().connect([this] { relayout(); });
    key_pressed.connect([this](key_event& ev) {
        if (!effectively_enabled())
            return;
        if (ev.key == SDLK_LEFT || ev.key == SDLK_RIGHT)
        {
            move_current(ev.key == SDLK_RIGHT ? 1 : -1);
            ev.accepted = true;
        }
    });
    update_implicit_size();
}

tracking_ptr<tab_button> tab_bar::add_tab(std::string value)
{
    auto result = add<tab_button>();
    tabs_.push_back(result);
    result->text = std::move(value);
    result->clicked.connect([this, weak = item::tracking_from(result.get())] {
        for (std::size_t i = 0; i < tabs_.size(); ++i)
        {
            if (tabs_[i].get() == weak.get())
            {
                current_index = static_cast<int>(i);
                activated(static_cast<int>(i));
                return;
            }
        }
    });
    result->implicit_width.value_changed().connect([this] { relayout(); });
    if (current_index < 0)
        current_index = 0;
    synchronize_tabs();
    relayout();
    return result;
}

tracking_ptr<tab_button> tab_bar::tab_at(int index) const
{
    if (index < 0 || index >= count())
        return {};
    return tabs_[static_cast<std::size_t>(index)];
}

void tab_bar::repair_index()
{
    if (repairing_)
        return;
    const int repaired = tabs_.empty()
        ? -1
        : std::clamp(*current_index, 0, count() - 1);
    if (repaired != *current_index)
    {
        repairing_ = true;
        current_index = repaired;
        repairing_ = false;
    }
}

void tab_bar::synchronize_tabs()
{
    for (std::size_t i = 0; i < tabs_.size(); ++i)
    {
        if (tabs_[i])
            tabs_[i]->checked = static_cast<int>(i) == *current_index;
    }
}

void tab_bar::relayout()
{
    const auto palette = resolved_theme();
    unit next_x = 0;
    unit tallest = palette.control_height;
    for (auto& tab : tabs_)
    {
        if (!tab)
            continue;
        tab->x = next_x;
        tab->y = 0;
        tab->width = *tab->implicit_width;
        tab->height = palette.control_height;
        next_x += *tab->width + *spacing;
        tallest = std::max(tallest, *tab->height);
    }
    if (!tabs_.empty())
        next_x -= *spacing;
    implicit_width = std::max(unit{0}, next_x);
    implicit_height = tallest;
}

void tab_bar::move_current(int direction)
{
    if (tabs_.empty())
        return;
    int next = *current_index;
    for (int attempt = 0; attempt < count(); ++attempt)
    {
        next = (next + direction + count()) % count();
        auto candidate = tabs_[static_cast<std::size_t>(next)];
        if (candidate && candidate->enabled)
        {
            current_index = next;
            for (auto& tab : tabs_)
            {
                if (tab && tab.get() != candidate.get())
                    tab->focus = false;
            }
            candidate->focus = true;
            activated(next);
            return;
        }
    }
}

void tab_bar::update_implicit_size()
{
    relayout();
}

void tab_bar::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}

} // namespace circle
