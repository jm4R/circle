#include <circle/accessibility.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/menu_bar_item.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {
namespace {

// Basic MenuBarItem.padding, leftPadding and rightPadding.
constexpr unit vertical_padding = 6;
constexpr unit left_padding = 12;
constexpr unit right_padding = 16;

} // namespace

menu_bar_item::menu_bar_item()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    focus_policy = circle::focus_policy::no_focus;
    icon.width = 24;
    icon.height = 24;
    update_icon_color();
    menu.value_changed().connect([this] { adopt_menu(); });
    highlighted.value_changed().connect([this] { redraw(); });
    // Like QQuickMenuBarItem, a press (or Space) opens the menu and a press
    // while it is open closes it.
    pressed.value_changed().connect([this](bool value) {
        if (!value || !*menu || !*enabled)
        {
            return;
        }
        if (auto value = *menu; value->visible)
        {
            value->close();
            return;
        }
        open_menu();
    });
    update_implicit_size();
}

void menu_bar_item::adopt_menu()
{
    title_changed_.disconnect();
    menu_about_to_show_.disconnect();
    menu_about_to_hide_.disconnect();
    auto value = *menu;
    if (!value)
    {
        text = std::string{};
        highlighted = false;
        return;
    }
    value->set_parent(tracking_from(this));
    // A press on this item toggles the menu instead of dismissing it, while a
    // press on another item of the bar closes it before that item opens its
    // own.
    value->close_policy =
        popup::close_on_escape | popup::close_on_press_outside_parent;
    text = *value->title;
    title_changed_ = value->title.value_changed().connect(
        [this](const std::string& title) { text = title; });
    menu_about_to_show_ =
        value->about_to_show.connect([this] { highlighted = true; });
    menu_about_to_hide_ =
        value->about_to_hide.connect([this] { highlighted = false; });
    highlighted = *value->visible;
}

void menu_bar_item::open_menu()
{
    if (!*menu)
    {
        return;
    }
    auto self = item::tracking_from(this);
    auto value = *menu;
    value->open_below(*this, 0);
    if (self)
    {
        triggered();
    }
}

void menu_bar_item::activate_mnemonic()
{
    if (*menu && *enabled && !(*menu)->visible)
    {
        open_menu();
    }
}

void menu_bar_item::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto content = icon_label_implicit_size();
    // The Basic background is a square of the control height.
    implicit_width = std::max(palette.control_height,
                              content.width + left_padding + right_padding);
    implicit_height =
        std::max(palette.control_height, content.height + vertical_padding * 2);
}

color menu_bar_item::default_icon_color() const
{
    const auto palette = resolved_theme();
    return *enabled ? palette.foreground : palette.foreground_disabled;
}

void menu_bar_item::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    if (*pressed || *highlighted)
    {
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                                  palette.surface_pressed);
    }
    draw_icon_label(ctx,
                    {left_padding, 0,
                     std::max(unit{0}, *width - left_padding - right_padding),
                     *height},
                    default_icon_color(), true);
}

void menu_bar_item::describe_accessibility(
    accessible_description& description) const
{
    abstract_button::describe_accessibility(description);
    description.role = accessible_role::menu_item;
    if (const auto child = *menu)
    {
        description.states |= accessible_state::expandable;
        if (child->visible)
        {
            description.states |= accessible_state::expanded;
        }
    }
}

} // namespace circle
