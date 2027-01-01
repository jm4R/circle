#include <circle/accessibility.hpp>
#include <circle/controls/header_view.hpp>

#include <circle/reactive/bind.hpp>
#include <circle/theme.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

namespace detail {

class header_model : public table_model<std::string>
{
public:
    explicit header_model(bool horizontal) : horizontal_{horizontal} {}

    int rows() const override { return horizontal_ ? count_ > 0 : count_; }
    int columns() const override { return horizontal_ ? count_ : count_ > 0; }
    std::string at(int row, int column) const override
    {
        const int index = horizontal_ ? column : row;
        return index < static_cast<int>(labels_.size())
                   ? labels_[static_cast<std::size_t>(index)]
                   : std::to_string(index + 1);
    }

    void reset(int count, std::vector<std::string> labels)
    {
        count_ = count;
        labels_ = std::move(labels);
        model_reset();
    }

private:
    bool horizontal_;
    int count_{};
    std::vector<std::string> labels_;
};

namespace {

class header_cell : public item
{
public:
    property<std::string> text;

    header_cell()
    {
        redraw_on(text);
        text.value_changed() += [this] { update_implicit_size(); };
        update_implicit_size();
    }

    void describe_accessibility(
        accessible_description& description) const override
    {
        item::describe_accessibility(description);
        description.role = accessible_role::static_text;
        description.name = *text;
    }

protected:
    void on_theme_changed() override
    {
        update_implicit_size();
        redraw();
    }

    void draw(gfx::context ctx) override
    {
        const auto palette = resolved_theme();
        const unit line = palette.border_width;
        fill_rounded_rect(ctx, 0, 0, *width, *height, 0, palette.surface);
        fill_rounded_rect(ctx, *width - line, 0, line, *height, 0,
                          palette.border);
        fill_rounded_rect(ctx, 0, *height - line, *width, line, 0,
                          palette.border);
        const unit padding = palette.item_spacing;
        draw_elided_text(
            ctx, *text,
            *enabled ? palette.foreground : palette.foreground_disabled,
            palette, padding, 0, std::max(unit{0}, *width - 2 * padding),
            *height, 0.5f);
    }

private:
    void update_implicit_size()
    {
        const auto palette = resolved_theme();
        implicit_width =
            measure_text_width(*text, palette) + 2 * palette.item_spacing;
        implicit_height =
            label_control_height(*text, palette, palette.small_control_height);
    }
};

} // namespace

accessible_role header_view::cell_role() const
{
    return *sync_direction == sync_vertically ? accessible_role::row_header
                                              : accessible_role::column_header;
}

header_view::header_view(sync_direction_t direction)
    : model_{make_ptr<header_model>(direction == sync_horizontally)}
{
    sync_direction = direction;
    key_navigation_enabled = false;
    pointer_navigation_enabled = false;
    // At least one pixel, or no title would ever be shown and measured.
    if (direction == sync_horizontally)
    {
        resizable_columns = true;
        implicit_height = BIND((content_height, size), std::max(unit{1}, size));
    }
    else
    {
        resizable_rows = true;
        implicit_width = BIND((content_width, size), std::max(unit{1}, size));
    }
    set_delegate<header_cell>(
        [](header_cell& cell, property<int>&, property<int>&,
           property<std::string>& data) { cell.text = BIND_EQ(data); });
    set_model(model_);
    const auto follow = [this] { follow_table(); };
    labels.value_changed() += follow;
    sync_view.value_changed() += follow;
}

header_view::~header_view() = default;

void header_view::follow_table()
{
    table_connections_.clear();
    const auto table = *sync_view;
    const bool horizontal = *sync_direction == sync_horizontally;
    const auto update = [this, horizontal] {
        const auto current = *sync_view;
        const int count = !current     ? static_cast<int>(labels->size())
                          : horizontal ? *current->columns
                                       : *current->rows;
        model_->reset(count, *labels);
    };
    if (table)
    {
        auto& count = horizontal ? table->columns : table->rows;
        table_connections_.push_back(count.value_changed().connect(update));
        // As in Qt, a header is as long as its table unless it has a size.
        auto& own = horizontal ? implicit_width : implicit_height;
        auto& length = horizontal ? table->width : table->height;
        own = *length;
        table_connections_.push_back(length.value_changed().connect(
            [&own](unit value) { own = value; }));
    }
    update();
}

} // namespace detail

horizontal_header_view::horizontal_header_view()
    : header_view{sync_horizontally}
{
}

vertical_header_view::vertical_header_view() : header_view{sync_vertically} {}

} // namespace circle
