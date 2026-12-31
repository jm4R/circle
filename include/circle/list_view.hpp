#pragma once

#include <circle/export.hpp>

#include <circle/item_view.hpp>

#include <functional>
#include <string>
#include <utility>

namespace circle {

class CIRCLE_API list_view_base : public item_view_base
{
public:
    enum orientation_t
    {
        vertical,
        horizontal
    };

public: /*properties*/
    property<orientation_t> orientation{vertical};
    // Each row takes the size of its delegate along the scrolling axis: height
    // when vertical, width when horizontal. The other axis is stretched to the
    // viewport. Rows not shown yet count with the average of the others. A
    // cell_size above 0 gives all rows that size without measuring them.
    property<unit> cell_size{0};
    property<unit> spacing{0};
    // Section of the first visible row; see list_view::set_section().
    readonly_property<std::string, list_view_base> current_section;
    // Keeps the label of the current section at the start of the view, like
    // ViewSection.CurrentLabelAtStart.
    property<bool> current_label_at_start{false};

public:
    ~list_view_base() override;

    void increment_current_index();
    void decrement_current_index();

protected:
    list_view_base();

    bool navigate(key_code key) override;
    unit fixed_row_size() const override { return *cell_size; }
    bool keeps_label_at_start() const override
    {
        return *current_label_at_start;
    }
    void publish_section(std::string value) override;
    // Rows with labels differ in size even with a cell_size.
    void update_row_mode();
};

template <typename T>
class list_view : public detail::item_view<T, list_view_base>
{
public:
    // Splits the rows into sections: rows in a row with equal texts belong
    // together, and the first of them gets a label above it. `criterion` is a
    // function or a member of the row; `setup` gets the label and the text of
    // its section.
    template <typename LabelType, typename Criterion>
    void set_section(
        Criterion criterion,
        std::function<void(LabelType&, property<std::string>&)> setup)
    {
        this->template install_section<LabelType>(std::move(criterion),
                                                  std::move(setup));
        this->update_row_mode();
        this->update_visible();
    }
    void clear_section()
    {
        this->remove_section();
        this->update_row_mode();
        this->update_visible();
    }
};

} // namespace circle
