#include <circle/accessibility.hpp>
#include <circle/controls/menu.hpp>
#include <circle/scene.hpp>

#include "private/mnemonic.hpp"
#include "private/popup_panel.hpp"

#include <algorithm>
#include <utility>

namespace circle {

namespace {
constexpr unsigned sub_menu_hover_delay = 225;
} // namespace

menu::menu()
{
    focus = true;
    padding = 0;
    margins = 0;
    view_ = detail::make_scrolled_content(*this);

    cascade = BIND_EQ(default_cascade_);
    close_policy = BIND(
        (cascading_sub_menu_, cascading),
        unsigned(close_on_escape | (cascading ? close_on_press_outside_parent
                                              : close_on_press_outside)));
    current_index.value_changed() += [this] { update_current_item(); };
    closed += [this] {
        if (cascade)
        {
            current_index.set_current_value(-1);
        }
    };
    key_pressed.connect_own([this](key_event& ev) {
        if (ev.accepted)
        {
            return;
        }
        switch (ev.key)
        {
        case key_code::down:
        case key_code::up:
            ev.accepted = true;
            focus_next(ev.key == key_code::down ? 1 : -1);
            return;
        case key_code::right:
            if (auto row = item_at(*current_index); row && *row->sub_menu)
            {
                ev.accepted = true;
                open_sub_menu(*row, true);
                return;
            }
            root_menu().horizontal_navigation_(ev);
            return;
        case key_code::left:
            if (parent_menu_)
            {
                ev.accepted = true;
                return_to_parent();
                return;
            }
            horizontal_navigation_(ev);
            return;
        default:
            break;
        }

        const auto modifiers = key_modifiers::control | key_modifiers::meta;
        if ((ev.modifiers & modifiers) != key_modifiers::none)
        {
            return;
        }
        const auto key =
            detail::mnemonic_key_of(static_cast<std::uint32_t>(ev.key));
        if (key == 0)
        {
            return;
        }
        for (auto& entry : items_)
        {
            if (entry.row->enabled && entry.row->visible &&
                entry.row->mnemonic_key() == key)
            {
                ev.accepted = true;
                entry.row->activate_mnemonic();
                return;
            }
        }
    });
}

menu::~menu()
{
    auto child = std::exchange(open_sub_menu_, {});
    for (auto& entry : items_)
    {
        entry.sub_menu_destroyed.disconnect();
        if (auto sub = *entry.row->sub_menu)
        {
            sub->parent_menu_ = {};
            sub->default_cascade_ = true;
            sub->cascading_sub_menu_ = false;
        }
    }
    if (child)
    {
        child->close();
    }
}

tracking_ptr<menu_item> menu::add_item(std::string value)
{
    auto created = make_ptr<menu_item>();
    created->text = std::move(value);
    return add_owned_item(std::move(created));
}

menu::entry menu::make_entry(ptr<menu_item> row)
{
    entry result;
    result.row = row;
    result.owner = std::move(row);
    return result;
}

tracking_ptr<menu_item> menu::add_owned_item(ptr<menu_item> row)
{
    return insert_entry(row_count(), make_entry(std::move(row)));
}

void menu::add(tracking_ptr<menu_item> row)
{
    if (!row || index_of(*row) >= 0)
    {
        return;
    }
    entry added;
    added.row = row;
    added.row_destroyed = row.before_destroyed().connect(
        [self = tracking_from(this), row]() mutable {
            if (self)
            {
                self->forget_row(row);
            }
        });
    insert_entry(row_count(), std::move(added));
}

void menu::forget_row(const tracking_ptr<menu_item>& row)
{
    const auto found = std::ranges::find_if(
        items_, [&](const entry& value) { return value.row.owner_equal(row); });
    if (found == items_.end())
    {
        return;
    }
    const auto current = item_at(*current_index);
    items_.erase(found);
    auto self = tracking_from(this);
    current_index.set_current_value(current ? index_of(*current) : -1);
    if (self)
    {
        update_count_and_layout();
    }
}

void menu::add_menu(tracking_ptr<menu> value)
{
    insert_menu(row_count(), std::move(value));
}

void menu::insert_menu(int index, tracking_ptr<menu> value)
{
    if (!value || value->parent_menu_ || value->visible)
    {
        return;
    }
    for (auto* ancestor = this; ancestor;
         ancestor = ancestor->parent_menu_.get())
    {
        if (ancestor == value.get())
        {
            return;
        }
    }

    auto added = make_entry(make_ptr<menu_item>());
    added.row->sub_menu.set(value);
    added.row->text = BIND_EQ(value->title);
    auto self = tracking_from(this);
    auto row = added.row;
    added.sub_menu_destroyed =
        value.before_destroyed().connect([self, row]() mutable {
            if (self && row)
            {
                self->erase_sub_menu(self->index_of(*row), true);
            }
        });
    value->parent_menu_ = self;
    value->default_cascade_ = BIND_EQ(cascade);
    if (self && value)
    {
        insert_entry(index, std::move(added));
    }
}

tracking_ptr<menu_item> menu::insert_entry(int index, entry value)
{
    index = std::clamp(index, 0, row_count());
    auto row = value.row;
    auto self = tracking_from(this);
    const auto current = item_at(*current_index);
    items_.insert(items_.begin() + index, std::move(value));
    child_host().add(row);
    if (row && *row->sub_menu)
    {
        // As in Qt Quick, a submenu belongs to its item.
        (*row->sub_menu)->set_parent(row);
    }
    if (!self || !row)
    {
        return {};
    }
    row->menu.set(self);
    row->width = BIND_EQ(available_width);
    row->clicked.connect([self, row]() mutable {
        if (!self || !row)
        {
            return;
        }
        row->triggered();
        if (self && row)
        {
            if (*row->sub_menu)
            {
                self->open_sub_menu(*row, true);
            }
            else
            {
                self->dismiss();
            }
        }
    });
    row->hovered.value_changed().connect([self, row](bool hovered) mutable {
        if (self && row && hovered)
        {
            self->on_entry_hovered(*row);
        }
    });
    row->active_focus.value_changed().connect(
        [self, row](bool focused) mutable {
            if (self && row && focused)
            {
                self->current_index.set_current_value(self->index_of(*row));
            }
        });
    auto relayout_menu = [self]() mutable {
        if (self)
        {
            self->relayout();
        }
    };
    row->implicit_width.value_changed().connect(relayout_menu);
    row->implicit_height.value_changed().connect(relayout_menu);
    if (current)
    {
        current_index.set_current_value(index_of(*current));
    }
    if (self)
    {
        update_count_and_layout();
    }
    return row;
}

tracking_ptr<menu_item> menu::item_at(int index) const
{
    if (index < 0 || index >= row_count())
    {
        return {};
    }
    return items_[static_cast<std::size_t>(index)].row;
}

tracking_ptr<menu> menu::menu_at(int index) const
{
    const auto row = item_at(index);
    return row ? *row->sub_menu : tracking_ptr<menu>{};
}

void menu::remove_menu(const menu& value)
{
    for (int index = 0; index < row_count(); ++index)
    {
        if (menu_at(index).get() == &value)
        {
            take_menu(index);
            return;
        }
    }
}

tracking_ptr<menu> menu::take_menu(int index)
{
    auto value = menu_at(index);
    if (value)
    {
        erase_sub_menu(index, false);
    }
    return value;
}

void menu::erase_sub_menu(int index, bool destroying)
{
    if (index < 0 || index >= row_count())
    {
        return;
    }
    auto self = tracking_from(this);
    const auto current = item_at(*current_index);
    auto removed = std::move(items_[index]);
    items_.erase(items_.begin() + index);
    removed.sub_menu_destroyed.disconnect();
    auto value = *removed.row->sub_menu;
    if (value && !destroying)
    {
        value->parent_menu_ = {};
        value->default_cascade_ = true;
        value->cascading_sub_menu_ = false;
        value->close();
        if (value && value->parent().get() == removed.row.get())
        {
            value->set_parent({});
        }
    }
    if (self)
    {
        current_index.set_current_value(current ? index_of(*current) : -1);
    }
    if (self)
    {
        update_count_and_layout();
    }
}

void menu::update_count_and_layout()
{
    auto self = tracking_from(this);
    count.set(row_count());
    if (self)
    {
        relayout();
    }
}

int menu::index_of(const menu_item& row) const
{
    for (int index = 0; index < row_count(); ++index)
    {
        if (items_[index].row.get() == &row)
        {
            return index;
        }
    }
    return -1;
}

void menu::set_visible(bool value)
{
    auto self = tracking_from(this);
    if (value && !visible)
    {
        auto owner = parent_menu_;
        cascading_sub_menu_ = owner && *cascade;
        current_index.set_current_value(-1);
        if (self && owner)
        {
            prepare_sub_menu(*owner);
        }
    }
    if (!value)
    {
        close_sub_menu();
    }
    if (self)
    {
        popup::set_visible(value);
    }
}

void menu::prepare_sub_menu(menu& owner)
{
    auto self = tracking_from(this);
    auto parent = tracking_from(&owner);
    int index = 0;
    while (index < owner.row_count() && owner.menu_at(index) != self)
    {
        ++index;
    }
    auto row = owner.item_at(index);
    if (!row)
    {
        return;
    }

    owner.current_index.set_current_value(index);
    if (!self || !parent || !row || self->parent_menu_ != parent)
    {
        return;
    }
    owner.open_sub_menu_ = self;
    if (!cascading_sub_menu_)
    {
        owner.popup::set_visible(false);
    }
}

void menu::place(circle::scene& owner)
{
    if (!parent_menu_ || !parent())
    {
        popup::place(owner);
        return;
    }
    limit_height(*owner.height);
    // Beside the parent menu, or on its other side when there is no room; a
    // menu that does not cascade takes the parent menu's place.
    const auto& above = *parent_menu_;
    const auto [left, top] = above.map_to_scene(0, 0);
    point position{left + (*above.width - *width) / 2,
                   top + (*above.height - *height) / 2};
    if (cascading_sub_menu_)
    {
        position.y = parent()->map_to_scene(0, 0).second;
        position.x = left + *above.width - *overlap;
        if (position.x + *width > *owner.width)
        {
            position.x = left - *width + *overlap;
        }
    }
    position.x = std::clamp(position.x, unit{0},
                            std::max(unit{0}, *owner.width - *width));
    position.y = std::clamp(position.y, unit{0},
                            std::max(unit{0}, *owner.height - *height));
    set_scene_position(position);
}

void menu::dismiss()
{
    root_menu().close();
}

menu& menu::root_menu()
{
    auto* root = this;
    while (root->parent_menu_)
    {
        root = root->parent_menu_.get();
    }
    return *root;
}

void menu::dismiss_on_escape()
{
    close();
}

bool menu::outside_parent(point position) const
{
    if (!cascading_sub_menu_)
    {
        return popup::outside_parent(position);
    }
    for (auto ancestor = parent_menu_; ancestor;
         ancestor = ancestor->parent_menu_)
    {
        if (ancestor->visible &&
            ancestor->contains_point(position.x, position.y))
        {
            return false;
        }
    }
    return true;
}

void menu::update_implicit_size()
{
    // As in Qt Quick, longer labels are elided instead of widening the menu.
    // Only the shortcuts, which Qt's Basic style does not show, get extra room.
    const unit default_width = resolved_theme().menu_width;
    unit widest = default_width;
    unit content_height{};
    for (const auto& entry : items_)
    {
        const auto& row = *entry.row;
        const unit shortcut = row.shortcut_width();
        widest = std::max(
            widest,
            std::min(default_width, *row.implicit_width - shortcut) + shortcut);
        content_height += *row.implicit_height;
    }
    implicit_width = widest;
    implicit_height =
        content_height + padding_of(top_padding) + padding_of(bottom_padding);
    arrange();
}

void menu::on_theme_changed()
{
    popup::on_theme_changed();
    relayout();
}

void menu::relayout()
{
    // Like the ListView of a Qt Quick Menu, rows keep their implicit heights
    // (a multi-line item is taller) and stack without gaps.
    unit next_y{};
    for (auto& entry : items_)
    {
        auto& row = *entry.row;
        row.x = 0;
        row.y = next_y;
        row.height = *row.implicit_height;
        next_y += *row.height;
    }
    view_->content_height = next_y;
    update_implicit_size();
}

void menu::show_current_item()
{
    if (const auto row = item_at(*current_index))
    {
        detail::scroll_into_view(*view_, *row->y, *row->height);
    }
}

void menu::focus_next(int direction)
{
    const int current = item_at(*current_index) ? *current_index : -1;
    if (current < 0 && direction < 0)
    {
        return;
    }
    for (int index = current + direction; index >= 0 && index < row_count();
         index += direction)
    {
        const auto candidate = item_at(index);
        if (candidate->enabled && candidate->visible)
        {
            current_index.set_current_value(index);
            return;
        }
    }
}

void menu::update_current_item()
{
    auto self = tracking_from(this);
    if (hover_timer_)
    {
        hover_timer_->stop();
    }
    auto current = item_at(*current_index);
    // Copy the tracking handles because a highlight or focus observer can
    // remove an entry while the current item is being published.
    std::vector<tracking_ptr<menu_item>> rows;
    rows.reserve(items_.size());
    for (const auto& entry : items_)
    {
        rows.push_back(entry.row);
    }
    for (auto& row : rows)
    {
        if (!self || current != item_at(*current_index))
        {
            return;
        }
        if (row && row != current)
        {
            row->highlighted = false;
            if (row)
            {
                row->focus = false;
            }
        }
    }
    if (self && current)
    {
        show_current_item();
        current->highlighted = true;
        if (self && current && current == item_at(*current_index))
        {
            if (visible)
            {
                current->force_active_focus();
            }
            else
            {
                current->focus = true;
            }
        }
    }
    else if (self && visible)
    {
        force_active_focus();
    }
    if (self && current == item_at(*current_index) && open_sub_menu_ &&
        (!current || *current->sub_menu != open_sub_menu_))
    {
        close_sub_menu();
    }
}

void menu::on_entry_hovered(const menu_item& row)
{
    if (!visible || !row.enabled || *current_index == index_of(row))
    {
        return;
    }
    auto self = tracking_from(this);
    auto hovered = item_at(index_of(row));
    current_index.set_current_value(index_of(row));
    if (!self || !hovered || !*hovered->sub_menu ||
        !(*hovered->sub_menu)->cascade)
    {
        return;
    }
    auto* owner = scene();
    if (!owner)
    {
        return;
    }
    hover_timer_ = make_ptr<timer>(owner->runtime_service());
    hover_timer_->interval = sub_menu_hover_delay;
    hover_timer_->triggered += [self, hovered]() mutable {
        if (self && hovered && hovered->hovered && self->visible &&
            self->item_at(*self->current_index) == hovered)
        {
            self->open_sub_menu(*hovered, false);
        }
    };
    hover_timer_->start();
}

void menu::open_sub_menu(const menu_item& row, bool select_first)
{
    auto child = *row.sub_menu;
    if (!child || !row.enabled || !visible)
    {
        return;
    }

    auto self = tracking_from(this);
    auto source = item_at(index_of(row));
    current_index.set_current_value(index_of(row));
    if (!self || !source || !child)
    {
        return;
    }
    if (child->visible)
    {
        if (select_first)
        {
            child->force_active_focus(circle::focus_reason::popup);
            if (child && *child->current_index < 0)
            {
                child->focus_next(1);
            }
        }
        return;
    }
    child->open();
    if (child && select_first)
    {
        child->focus_next(1);
    }
}

void menu::close_sub_menu()
{
    if (hover_timer_)
    {
        hover_timer_->stop();
    }
    if (auto child = std::exchange(open_sub_menu_, {}))
    {
        child->close();
    }
}

void menu::return_to_parent()
{
    auto parent = parent_menu_;
    const int parent_index = parent ? *parent->current_index : -1;
    const bool reopen = parent && !parent->visible;
    close();
    if (parent && reopen)
    {
        parent->open();
        if (parent)
        {
            parent->current_index.set_current_value(parent_index);
        }
    }
}

void menu::describe_accessibility(accessible_description& description) const
{
    popup::describe_accessibility(description);
    description.role = accessible_role::popup_menu;
}

} // namespace circle
