#include <circle/accessibility.hpp>
#include <circle/controls/menu_bar.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {
namespace {

struct menu_bar_item_state : attached_object
{
    item_ptr bar;
    scoped_connection implicit_width_changed;
    scoped_connection implicit_height_changed;
    scoped_connection hovered_changed;
    scoped_connection menu_changed;
    scoped_connection menu_about_to_show;
    scoped_connection menu_key_pressed;
};

// Item clears its visual owners before destroying attached objects.
struct menu_owners : attached_object
{
    std::vector<ptr<menu>> values;
};

} // namespace

menu_bar::menu_bar()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    spacing.value_changed().connect([this] { update_implicit_size(); });
    update_implicit_size();
}

menu_bar::~menu_bar() = default;

tracking_ptr<menu> menu_bar::add_menu(std::string title)
{
    auto created = make_ptr<menu>();
    created->title = std::move(title);
    return add_owned_menu(std::move(created));
}

tracking_ptr<menu> menu_bar::add_owned_menu(ptr<menu> value)
{
    auto result = static_pointer_cast<menu>(item::tracking_from(value.get()));
    attached<menu_owners>().values.push_back(std::move(value));
    add_menu(result);
    return result;
}

void menu_bar::object_added(const tracking_ptr<object>& value)
{
    if (dynamic_cast<menu*>(value.get()))
    {
        add_menu(static_pointer_cast<menu>(value));
    }
}

void menu_bar::add_menu(tracking_ptr<menu> value)
{
    insert_menu(*count, std::move(value));
}

void menu_bar::insert_menu(int index, tracking_ptr<menu> value)
{
    if (!value)
    {
        return;
    }
    auto created = make_ptr<menu_bar_item>();
    created->menu = std::move(value);
    insert_owned(std::clamp(index, 0, *count), std::move(created));
}

void menu_bar::remove_menu(const menu& value)
{
    for (int index = 0; index < *count; ++index)
    {
        if (menu_at(index).get() == &value)
        {
            take_menu(index);
            return;
        }
    }
}

ptr<menu> menu_bar::take_menu(int index)
{
    auto value = menu_at(index);
    if (!value)
    {
        return {};
    }
    take_item(index);
    auto* owners = find_attached<menu_owners>();
    if (!owners)
    {
        return {};
    }
    auto& menus = owners->values;
    auto found =
        std::find_if(menus.begin(), menus.end(), [&](const auto& owned) {
            return owned.get() == value.get();
        });
    if (found == menus.end())
    {
        return {};
    }
    auto result = std::move(*found);
    menus.erase(found);
    return result;
}

tracking_ptr<menu> menu_bar::menu_at(int index) const
{
    auto* bar_item = dynamic_cast<menu_bar_item*>(item_at(index).get());
    return bar_item ? *bar_item->menu : tracking_ptr<menu>{};
}

void menu_bar::content_added(item& content)
{
    auto* bar_item = dynamic_cast<menu_bar_item*>(&content);
    if (!bar_item)
    {
        return;
    }
    auto& state = content.attached<menu_bar_item_state>();
    if (state.bar.get() == this)
    {
        return;
    }
    state.bar = item::tracking_from(this);
    auto self = item::tracking_from(this);
    auto added =
        static_pointer_cast<menu_bar_item>(item::tracking_from(bar_item));
    const auto owns = [this, self, added]() -> menu_bar* {
        return self && added && index_of(added.get()) >= 0 ? this : nullptr;
    };
    auto update_size = [owns]() mutable {
        if (auto* bar = owns())
        {
            bar->update_implicit_size();
        }
    };
    state.implicit_width_changed =
        content.implicit_width.value_changed().connect(update_size);
    state.implicit_height_changed =
        content.implicit_height.value_changed().connect(update_size);
    // As in Qt Quick, while a menu of the bar is open, hovering another item
    // opens that item's menu instead.
    state.hovered_changed = bar_item->hovered.value_changed().connect(
        [owns, added](bool hovered) mutable {
            auto* bar = owns();
            if (hovered && bar && *added->menu && !(*added->menu)->visible &&
                bar->has_open_menu())
            {
                added->activate_mnemonic();
            }
        });
    auto follow_menu = [owns, added]() mutable {
        auto* bar = owns();
        if (!bar)
        {
            return;
        }
        auto& state = added->attached<menu_bar_item_state>();
        state.menu_about_to_show.disconnect();
        state.menu_key_pressed.disconnect();
        if (auto value = *added->menu)
        {
            state.menu_about_to_show =
                value->about_to_show.connect([owns, added]() mutable {
                    if (auto* bar = owns())
                    {
                        bar->close_menus_except(*added);
                    }
                });
            state.menu_key_pressed = value->horizontal_navigation_.connect(
                [owns, added](key_event& ev) mutable {
                    auto* bar = owns();
                    if (bar && !ev.accepted &&
                        (ev.key == key_code::left || ev.key == key_code::right))
                    {
                        bar->open_neighbour_of(
                            *added, ev.key == key_code::right ? 1 : -1);
                        ev.accepted = true;
                    }
                });
        }
        bar->update_menus();
    };
    state.menu_changed = bar_item->menu.value_changed().connect(follow_menu);
    follow_menu();
}

void menu_bar::content_changed()
{
    update_menus();
    update_implicit_size();
}

void menu_bar::update_menus()
{
    std::vector<tracking_ptr<menu>> values;
    for (int index = 0; index < *count; ++index)
    {
        if (auto value = menu_at(index))
        {
            values.push_back(std::move(value));
        }
    }
    menus.set(std::move(values));
}

bool menu_bar::has_open_menu() const
{
    for (const auto& value : *menus)
    {
        if (value && value->visible)
        {
            return true;
        }
    }
    return false;
}

void menu_bar::close_menus_except(const menu_bar_item& opening)
{
    for (const auto& value : *menus)
    {
        if (value && value.get() != opening.menu->get() && value->visible)
        {
            auto open_menu = value;
            open_menu->close();
        }
    }
}

// Like Qt Quick, Left and Right in an open menu wrap around the bar, skipping
// disabled items.
void menu_bar::open_neighbour_of(const menu_bar_item& current, int direction)
{
    const int current_index = index_of(&current);
    if (current_index < 0)
    {
        return;
    }
    for (int step = 1; step < *count; ++step)
    {
        const int index =
            ((current_index + direction * step) % *count + *count) % *count;
        auto* candidate = dynamic_cast<menu_bar_item*>(item_at(index).get());
        if (candidate && *candidate->menu && candidate->enabled)
        {
            candidate->activate_mnemonic();
            return;
        }
    }
}

void menu_bar::update_implicit_size()
{
    unit content_width{};
    unit content_height{};
    int laid_out = 0;
    for (int index = 0; index < *count; ++index)
    {
        auto content = item_at(index);
        if (!content || !detail::explicitly_visible(*content))
        {
            continue;
        }
        content_width += *content->implicit_width;
        content_height = std::max(content_height, *content->implicit_height);
        ++laid_out;
    }
    if (laid_out > 1)
    {
        content_width += *spacing * static_cast<unit>(laid_out - 1);
    }
    // The Basic background has an implicit height only, that of an item.
    implicit_width = content_width;
    implicit_height = std::max(resolved_theme().control_height, content_height);
    relayout();
}

void menu_bar::relayout()
{
    // Like the Row content item of QML MenuBar, items keep their implicit
    // size at the top of the bar, whatever the bar's height.
    unit next_x{};
    for (int index = 0; index < *count; ++index)
    {
        auto content = item_at(index);
        if (!content || !detail::explicitly_visible(*content))
        {
            continue;
        }
        content->x = next_x;
        content->y = 0;
        content->width = *content->implicit_width;
        content->height = *content->implicit_height;
        next_x += *content->implicit_width + *spacing;
    }
}

void menu_bar::draw(gfx::context ctx)
{
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                              resolved_theme().surface);
}

void menu_bar::describe_accessibility(accessible_description& description) const
{
    container::describe_accessibility(description);
    description.role = accessible_role::menu_bar;
}

} // namespace circle
