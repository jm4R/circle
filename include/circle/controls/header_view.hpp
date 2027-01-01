#pragma once

#include <circle/export.hpp>

#include <circle/table_view.hpp>

#include <string>
#include <vector>

namespace circle {

namespace detail {

class header_model;

class CIRCLE_API header_view : public table_view<std::string>
{
public: /*properties*/
    // Texts of the columns or rows; those without one show their number.
    property<std::vector<std::string>> labels;

public:
    ~header_view() override;

protected:
    explicit header_view(sync_direction_t direction);
    accessible_role cell_role() const override;

private:
    void follow_table();

    ptr<header_model> model_;
    std::vector<scoped_connection> table_connections_;
};

} // namespace detail

// Titles above the columns of the table set as sync_view. The user can drag
// their borders, and cell_clicked reports the column, for example to sort by.
class CIRCLE_API horizontal_header_view : public detail::header_view
{
public:
    horizontal_header_view();
};

// Titles beside the rows of the table set as sync_view.
class CIRCLE_API vertical_header_view : public detail::header_view
{
public:
    vertical_header_view();
};

} // namespace circle
