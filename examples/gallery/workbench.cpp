#include "workbench.hpp"

#include <cmath>
#include <cstdio>

using namespace circle;

namespace {

std::string number_text(double value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", value);
    return buffer;
}

std::string quoted(const std::string& value)
{
    std::string result = "\"";
    for (const char letter : value)
    {
        if (letter == '\n')
        {
            result += "\\n";
            continue;
        }
        if (letter == '"' || letter == '\\')
        {
            result += '\\';
        }
        result += letter;
    }
    return result + "\"";
}

// Number of decimals that shows a step.
int decimals_of(double step)
{
    int result = 0;
    while (step < 0.999 && result < 4)
    {
        step *= 10;
        ++result;
    }
    return result;
}

void set_range(double_spin_box& editor, double from, double to, double step)
{
    editor.decimals = decimals_of(step);
    editor.from = from;
    editor.to = to;
    editor.step_size = step;
    editor.editable = true;
}

} // namespace

workbench::workbench(item& stage, grid_layout& options)
    : stage_{stage}, options_{options}
{
}

void workbench::flag(const std::string& name, property<bool>& value)
{
    auto editor = add_editor<switch_control>(name);
    editor->checked = BIND_EQ(value);
    editor->toggled +=
        [&value, self = editor.get()] { value = *self->checked; };
    watch(name, value,
          [](bool on) -> std::string { return on ? "true" : "false"; });
}

void workbench::number(const std::string& name, property<unit>& value,
                       double from, double to, double step)
{
    auto editor = add_editor<double_spin_box>(name);
    set_range(*editor, from, to, step);
    editor->value = BIND((value, now), static_cast<double>(now));
    editor->value_modified += [&value, self = editor.get()] {
        value = static_cast<unit>(*self->value);
    };
    watch(name, value, [](unit now) {
        const auto text = number_text(now);
        return text.find('.') == std::string::npos ? text : text + "f";
    });
}

void workbench::number(const std::string& name, property<double>& value,
                       double from, double to, double step)
{
    auto editor = add_editor<double_spin_box>(name);
    set_range(*editor, from, to, step);
    editor->value = BIND_EQ(value);
    editor->value_modified +=
        [&value, self = editor.get()] { value = *self->value; };
    watch(name, value, number_text);
}

void workbench::number(const std::string& name, property<int>& value, int from,
                       int to)
{
    auto editor = add_editor<spin_box>(name);
    editor->from = from;
    editor->to = to;
    editor->editable = true;
    editor->value = BIND_EQ(value);
    editor->value_modified +=
        [&value, self = editor.get()] { value = *self->value; };
    watch(name, value, [](int now) { return std::to_string(now); });
}

void workbench::text(const std::string& name, property<std::string>& value)
{
    auto editor = add_editor<text_field>(name);
    editor->text = BIND_EQ(value);
    editor->text_edited +=
        [&value, self = editor.get()] { value = *self->text; };
    watch(name, value, quoted);
}

void workbench::report(const std::string& event)
{
    last_event = event + " (" + std::to_string(++events_) + ")";
}

void workbench::add_line(std::string line)
{
    add_line([line = std::move(line)] { return line; });
}

void workbench::add_line(std::function<std::string()> line)
{
    lines_.push_back(std::move(line));
    update_code();
}

void workbench::update_code()
{
    std::string result;
    for (const auto& line : lines_)
    {
        if (const auto text = line(); !text.empty())
        {
            result += (result.empty() ? "" : "\n") + text;
        }
    }
    code = std::move(result);
}
