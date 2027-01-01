#pragma once

#include <circle/all.hpp>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Shows one control of a page with editors for its properties and writes the
// code that gives it the current values.
class workbench
{
public:
    // The control goes to the stage and the editors to the options.
    workbench(circle::item& stage, circle::grid_layout& options);
    workbench(const workbench&) = delete;
    workbench& operator=(const workbench&) = delete;

    circle::property<std::string> code;
    circle::property<std::string> last_event;

    // Creates the control in the middle of the stage. `name` is its variable in
    // the code.
    template <typename T>
    circle::tracking_ptr<T> show(const std::string& type,
                                 const std::string& name)
    {
        auto created = stage_.add<T>();
        prefix_ = name + "->";
        add_line("auto " + name + " = parent->add<circle::" + type + ">();");
        if constexpr (std::is_base_of_v<circle::item, T>)
        {
            created->anchors.center_in(created->parent());
        }
        return created;
    }

    // The next editors are for a part of the control that the code has as a
    // reference with this name.
    void edit(const std::string& reference) { prefix_ = reference + "."; }

    // The editors. A property appears in the code once it differs from the
    // value it has now, so set the values of the page afterwards.
    void flag(const std::string& name, circle::property<bool>& value);
    void number(const std::string& name, circle::property<circle::unit>& value,
                double from, double to, double step = 1);
    void number(const std::string& name, circle::property<double>& value,
                double from, double to, double step = 1);
    void number(const std::string& name, circle::property<int>& value, int from,
                int to);
    void text(const std::string& name, circle::property<std::string>& value);
    // Names are written as in code, without circle::.
    template <typename Enum>
    void choice(
        const std::string& name, circle::property<Enum>& value,
        std::vector<std::pair<std::string, std::type_identity_t<Enum>>> choices)
    {
        std::vector<std::string> labels;
        for (const auto& [label, choice] : choices)
        {
            labels.push_back(label.substr(label.rfind(':') + 1));
        }
        const auto index_of = [choices](const Enum& wanted) {
            for (std::size_t index = 0; index < choices.size(); ++index)
            {
                if (choices[index].second == wanted)
                {
                    return static_cast<int>(index);
                }
            }
            return -1;
        };
        auto editor = add_editor<circle::combo_box>(name);
        editor->model = std::move(labels);
        editor->current_index = circle::make_binding(index_of, value);
        editor->activated += [&value, choices](int index) {
            value = choices[static_cast<std::size_t>(index)].second;
        };
        watch(name, value, [choices, index_of](const Enum& current) {
            const int index = index_of(current);
            return index < 0
                       ? std::string{}
                       : "circle::" +
                             choices[static_cast<std::size_t>(index)].first;
        });
    }

    // Reports a signal under the stage.
    template <typename Signal>
    void event(const std::string& name, Signal& source)
    {
        source += [this, name] { report(name); };
    }
    void report(const std::string& event);

    // Adds lines that do not change, after those before.
    void add_line(std::string line);

    // Keeps a model as long as the page.
    template <typename Model, typename... Args>
    circle::tracking_ptr<Model> keep(Args&&... args)
    {
        auto owner = std::make_shared<circle::trackable<Model>>(
            std::forward<Args>(args)...);
        circle::tracking_ptr<Model> result = *owner;
        kept_.push_back(std::move(owner));
        return result;
    }

private:
    template <typename Editor>
    circle::tracking_ptr<Editor> add_editor(const std::string& name)
    {
        auto caption = options_.add<circle::label>();
        caption->text = name;
        caption->layout().alignment = circle::align_vcenter;
        auto editor = options_.add<Editor>();
        editor->layout().fill_width = true;
        editor->layout().alignment = circle::align_vcenter;
        editor->template attached<circle::accessible>().name = name;
        return editor;
    }

    template <typename T, typename Write>
    void watch(const std::string& name, circle::property<T>& value, Write write)
    {
        add_line(
            [prefix = prefix_ + name + " = ", initial = *value, &value, write] {
                return *value == initial ? std::string{}
                                         : prefix + write(*value) + ";";
            });
        value.value_changed() += [this] { update_code(); };
    }
    void add_line(std::function<std::string()> line);
    void update_code();

    circle::item& stage_;
    circle::grid_layout& options_;
    std::string prefix_;
    std::vector<std::function<std::string()>> lines_;
    std::vector<std::shared_ptr<void>> kept_;
    int events_{};
};
