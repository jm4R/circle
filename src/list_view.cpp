#include <circle/list_view.hpp>

#include <algorithm>

namespace circle {

list_view_base::list_view_base()
{
    cell_size.value_changed() += [this] {
        update_row_mode();
        refresh();
    };
    current_label_at_start.value_changed() += [this] { refresh(); };
    spacing.value_changed() += [this](unit value) {
        set_row_spacing(value);
        refresh();
    };
    orientation.value_changed() += [this](circle::orientation value) {
        set_vertical(value == circle::orientation::vertical);
    };
}

list_view_base::~list_view_base() = default;

void list_view_base::increment_current_index()
{
    step_to(*current_index + 1, 0);
}

void list_view_base::decrement_current_index()
{
    step_to(std::min(*current_index, *count) - 1, *count - 1);
}

bool list_view_base::navigate(key_code key)
{
    if (key == (is_vertical() ? key_code::up : key_code::left))
    {
        decrement_current_index();
        return true;
    }
    if (key == (is_vertical() ? key_code::down : key_code::right))
    {
        increment_current_index();
        return true;
    }
    return false;
}

void list_view_base::publish_section(std::string value)
{
    current_section.set(std::move(value));
}

void list_view_base::update_row_mode()
{
    set_fixed_row_size(has_sections() ? unit{0} : *cell_size);
}

} // namespace circle
