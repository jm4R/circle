#include <circle/accessibility.hpp>
#include <circle/controls/tab_bar.hpp>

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
    indicator_ = add<tab_indicator>();
    indicator_->height = 3;
    indicator_->visible = false;
    indicator_->z = 1;
    indicator_->x = BIND_EQ(indicator_x_);
    indicator_->y =
        BIND((height, bar_height), (indicator_->height, indicator_height),
             (position, placement),
             placement == footer ? unit{0} : bar_height - indicator_height);
    auto animation = make_ptr<number_animation>();
    animation->easing = easing::in_out_cubic;
    indicator_behavior_ =
        &behavior_on(indicator_x_, std::move(animation));
    update_motion();
    current_index.value_changed().connect([this] {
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
    auto result = add_item<tab_button>();
    result->text = std::move(value);
    return result;
}

tracking_ptr<tab_button> tab_bar::tab_at(int index) const
{
    return static_pointer_cast<tab_button>(
        item::tracking_from(dynamic_cast<tab_button*>(item_at(index).get())));
}

void tab_bar::content_added(item& content)
{
    auto added = item::tracking_from(&content);
    if (auto* button = dynamic_cast<abstract_button*>(&content))
    {
        button->clicked.connect(
            [self = item::tracking_from(this), added]() mutable {
                if (!self || !added)
                {
                    return;
                }
                auto* bar = static_cast<tab_bar*>(self.get());
                const int index = bar->index_of(added.get());
                if (index >= 0)
                {
                    bar->current_index = index;
                    bar->activated(index);
                }
            });
    }
    content.implicit_width.value_changed().connect(
        [self = item::tracking_from(this), added]() mutable {
            if (self && added)
            {
                auto* bar = static_cast<tab_bar*>(self.get());
                if (bar->index_of(added.get()) >= 0)
                {
                    bar->relayout();
                }
            }
        });
}

void tab_bar::content_changed()
{
    synchronize_tabs();
    relayout();
}

void tab_bar::synchronize_tabs()
{
    for (int i = 0; i < *count; ++i)
    {
        if (auto* button = dynamic_cast<abstract_button*>(item_at(i).get()))
        {
            button->checked = i == *current_index;
        }
    }
}

void tab_bar::relayout()
{
    const auto palette = resolved_theme();
    unit next_x = 0;
    unit tallest = palette.control_height;
    for (int i = 0; i < *count; ++i)
    {
        auto tab = item_at(i);
        if (!tab)
            continue;
        tab->x = next_x;
        tab->y = 0;
        tab->width = *tab->implicit_width;
        tab->height = palette.control_height;
        next_x += *tab->width + *spacing;
        tallest = std::max(tallest, *tab->height);
    }
    if (*count > 0)
    {
        next_x -= *spacing;
    }
    implicit_width = std::max(unit{0}, next_x);
    implicit_height = tallest;
    update_indicator();
}

void tab_bar::update_indicator()
{
    const auto current = item_at(*current_index);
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
    indicator_behavior_->enabled = scene() &&
                                   palette.animations_enabled &&
                                   palette.medium_animation_duration > 0;
}

void tab_bar::move_current(int direction)
{
    const int size = *count;
    if (size == 0)
    {
        return;
    }
    int next = *current_index;
    for (int attempt = 0; attempt < size; ++attempt)
    {
        next = (next + direction + size) % size;
        auto candidate = item_at(next);
        if (candidate && candidate->enabled)
        {
            current_index = next;
            candidate->force_active_focus(circle::focus_reason::other);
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

void tab_bar::describe_accessibility(accessible_description& description) const
{
    container::describe_accessibility(description);
    description.role = accessible_role::page_tab_list;
}

} // namespace circle
