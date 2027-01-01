#include <circle/accessibility.hpp>
#include <circle/controls/spin_box.hpp>

#include <algorithm>
#include <string>

namespace circle {

spin_box::spin_box()
{
    editor_validator_ = make_ptr<int_validator>();
    editor()->validator = item::tracking_from(editor_validator_.get());
    auto range_changed = [this] {
        editor_validator_->bottom = std::min(*from, *to);
        editor_validator_->top = std::max(*from, *to);
        normalize_value();
        refresh_children();
    };
    from.value_changed().connect(range_changed);
    to.value_changed().connect(range_changed);
    step_size.value_changed().connect([this] { refresh_children(); });
    value.value_changed().connect([this] {
        if (!updating_)
        {
            normalize_value();
        }
        update_text();
        refresh_children();
    });

    range_changed();
    update_text();
    refresh_children();
}

void spin_box::step(bool increase, bool user_initiated)
{
    const long long directed_step =
        *from > *to ? -static_cast<long long>(*step_size) : *step_size;
    const long long delta = increase ? directed_step : -directed_step;
    set_value(static_cast<long long>(*value) + delta, user_initiated, *wrap);
}

void spin_box::set_value(long long candidate, bool user_initiated,
                         bool allow_wrap)
{
    const long long lower = std::min(*from, *to);
    const long long upper = std::max(*from, *to);
    if (allow_wrap)
    {
        if (candidate > upper)
        {
            candidate = lower;
        }
        else if (candidate < lower)
        {
            candidate = upper;
        }
    }
    candidate = std::clamp(candidate, lower, upper);
    if (candidate == *value)
    {
        return;
    }
    updating_ = true;
    value.set_current_value(static_cast<int>(candidate));
    updating_ = false;
    if (user_initiated)
    {
        value_modified();
    }
}

void spin_box::normalize_value()
{
    if (updating_)
    {
        return;
    }
    const int lower = std::min(*from, *to);
    const int upper = std::max(*from, *to);
    const int normalized = std::clamp(*value, lower, upper);
    if (normalized != *value)
    {
        updating_ = true;
        value.set_current_value(normalized);
        updating_ = false;
    }
}

void spin_box::commit_editor()
{
    // QQuickSpinBox::valueFromText parses with QLocale::toInt, so text that is
    // not a number (empty, a lone sign) commits 0, clamped to the range.
    long long parsed = 0;
    try
    {
        std::size_t consumed = 0;
        const auto& typed = *editor()->text;
        const long long candidate = std::stoll(typed, &consumed);
        if (consumed == typed.size())
        {
            parsed = candidate;
        }
    }
    catch (...)
    {
    }
    set_value(parsed, true, false);
    update_text();
}

void spin_box::update_text()
{
    editor()->text = std::to_string(*value);
}

void spin_box::refresh_children()
{
    update_step_controls(*from < *to ? *value > *from : *value < *from,
                         *from < *to ? *value < *to : *value > *to);
}

void spin_box::describe_accessibility(accessible_description& description) const
{
    spin_box_control::describe_accessibility(description);
    description.range = {static_cast<double>(std::min(*from, *to)),
                         static_cast<double>(std::max(*from, *to)),
                         static_cast<double>(*value)};
}

} // namespace circle
