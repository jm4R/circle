#include <circle/accessibility.hpp>
#include <circle/controls/double_spin_box.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace circle {

double_spin_box::double_spin_box()
{
    auto range_changed = [this] {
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
    decimals.value_changed().connect([this] {
        normalize_value();
        update_text();
    });

    normalize_value();
    update_text();
    refresh_children();
}

void double_spin_box::step(bool increase, bool user_initiated)
{
    const double directed_step = *from > *to ? -*step_size : *step_size;
    set_value(*value + (increase ? directed_step : -directed_step),
              user_initiated);
}

double double_spin_box::constrained(double candidate) const
{
    candidate =
        std::clamp(candidate, std::min(*from, *to), std::max(*from, *to));
    const double factor = std::pow(10.0, std::clamp(*decimals, 0, 12));
    // Values too large to scale have no fraction to round.
    const double scaled = candidate * factor;
    return std::isfinite(scaled) ? std::round(scaled) / factor : candidate;
}

void double_spin_box::set_value(double candidate, bool user_initiated)
{
    if (std::isnan(candidate))
    {
        return;
    }
    const double lower = std::min(*from, *to);
    const double upper = std::max(*from, *to);
    if (wrap)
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
    candidate = constrained(candidate);
    if (candidate == *value)
    {
        return;
    }
    last_value_ = candidate;
    updating_ = true;
    value.set_current_value(candidate);
    updating_ = false;
    if (user_initiated)
    {
        value_modified();
    }
}

void double_spin_box::normalize_value()
{
    if (updating_)
    {
        return;
    }
    last_value_ = constrained(std::isnan(*value) ? last_value_ : *value);
    if (last_value_ != *value)
    {
        updating_ = true;
        value.set_current_value(last_value_);
        updating_ = false;
    }
}

void double_spin_box::commit_editor()
{
    auto field = editor();
    try
    {
        std::size_t consumed = 0;
        const double parsed = std::stod(*field->text, &consumed);
        if (consumed == field->text->size() && std::isfinite(parsed))
        {
            set_value(parsed, true);
            update_text();
            return;
        }
    }
    catch (...)
    {
    }
    update_text();
}

void double_spin_box::update_text()
{
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(std::clamp(*decimals, 0, 12))
           << *value;
    editor()->text = stream.str();
}

void double_spin_box::refresh_children()
{
    update_step_controls(*from < *to ? *value > *from : *value < *from,
                         *from < *to ? *value < *to : *value > *to);
}

void double_spin_box::describe_accessibility(
    accessible_description& description) const
{
    spin_box_control::describe_accessibility(description);
    description.range = {static_cast<double>(std::min(*from, *to)),
                         static_cast<double>(std::max(*from, *to)),
                         static_cast<double>(*value)};
}

} // namespace circle
