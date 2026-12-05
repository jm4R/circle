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

void double_spin_box::set_value(double candidate, bool user_initiated)
{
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
    candidate = std::clamp(candidate, lower, upper);
    const int precision = std::clamp(*decimals, 0, 12);
    const double factor = std::pow(10.0, precision);
    candidate = std::round(candidate * factor) / factor;
    if (candidate == *value)
    {
        return;
    }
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
    const double lower = std::min(*from, *to);
    const double upper = std::max(*from, *to);
    const int precision = std::clamp(*decimals, 0, 12);
    const double factor = std::pow(10.0, precision);
    const double normalized =
        std::round(std::clamp(*value, lower, upper) * factor) / factor;
    if (normalized != *value)
    {
        updating_ = true;
        value.set_current_value(normalized);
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

} // namespace circle
