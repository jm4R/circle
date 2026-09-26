#include <circle/controls/tab_bar.hpp>

#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <circle/easing.hpp>
#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>

#include "private/control_paint.hpp"


#include <algorithm>

namespace circle {

namespace {

class tab_indicator : public control
{
public:
    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override
    {
        const auto palette = resolved_theme();
        detail::fill_rounded_rect(
            ctx, 0, 0, *width, *height, *height * 0.5f,
            effectively_enabled() ? palette.accent
                                  : palette.foreground_disabled);
    }
};

} // namespace

tab_bar::tab_bar()
{
    cursor = "default";
    indicator_ = add<tab_indicator>();
    indicator_->height = 3;
    indicator_->visible = false;
    indicator_->z = 1;
    indicator_->x = BIND_EQ(indicator_x_);
    indicator_->y = BIND((height, bar_height),
                         (indicator_->height, indicator_height),
                         bar_height - indicator_height);
    auto animation = make_ptr<number_animation>();
    animation->easing = easing::in_out_cubic;
    indicator_behavior_ =
        &behavior_on(indicator_x_, std::move(animation));
    update_motion();
    current_index.value_changed().connect([this] {
        repair_index();
        synchronize_tabs();
        update_indicator();
    });
    spacing.value_changed().connect([this] { relayout(); });
    key_pressed.connect([this](key_event& ev) {
        if (!effectively_enabled())
            return;
        if (ev.key == key_code::left || ev.key == key_code::right)
        {
            move_current(ev.key == key_code::right ? 1 : -1);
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
    update_indicator();
}

void tab_bar::update_indicator()
{
    const auto current = tab_at(*current_index);
    if (!current || !indicator_)
    {
        if (indicator_)
            indicator_->visible = false;
        return;
    }

    const auto palette = resolved_theme();
    const unit padding = std::min(
        palette.horizontal_padding, std::max(unit{0}, *current->width * 0.5f));
    const unit target_x = *current->x + padding;
    indicator_->width = std::max(unit{0}, *current->width - padding * 2);
    indicator_->visible = true;

    if (!indicator_initialized_)
    {
        indicator_behavior_->enabled = false;
        indicator_x_ = target_x;
        indicator_initialized_ = true;
        update_motion();
        return;
    }
    indicator_x_ = target_x;
}

void tab_bar::update_motion()
{
    const auto palette = resolved_theme();
    indicator_behavior_->animation().duration =
        palette.medium_animation_duration;
    indicator_behavior_->enabled = scene() && app &&
                                   palette.animations_enabled &&
                                   palette.medium_animation_duration > 0;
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
    update_motion();
    relayout();
}

} // namespace circle
