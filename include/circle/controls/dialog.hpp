#pragma once

#include <circle/export.hpp>

#include <circle/controls/dialog_button_box.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/popup.hpp>

namespace circle {
class CIRCLE_API dialog : public popup, public standard_button_constants
{
public:
    enum result_t
    {
        rejected_result = 0,
        accepted_result = 1
    };
    property<std::string> title;
    property<int> result{rejected_result};
    property<unsigned> standard_buttons{no_button};
    property<item_ptr> header;
    property<item_ptr> footer;
    property<item_ptr> content_item;
    signal<> accepted, rejected, applied, discarded, help_requested, reset;

    dialog();
    void describe_accessibility(
        accessible_description& description) const override;
    void accept();
    void reject();
    void done(int value);
    tracking_ptr<button> standard_button(standard_button_t value) const;

protected:
    void update_implicit_size() override;
    void on_theme_changed() override;
    // Escape or an outside click rejects the dialog, as in Qt.
    void dismiss() override;

private:
    void relayout();
    void replace_part(item_ptr& previous, item_ptr next);
    void connect_button_boxes();
    void observe_parts();
    unit header_height() const;
    unit footer_height() const;
    item_ptr default_content_;
    item_ptr previous_header_, previous_footer_, previous_content_;
    scoped_connection default_content_changed_;
    scoped_connection default_footer_height_changed_;
    std::vector<scoped_connection> button_connections_;
    std::vector<scoped_connection> part_size_connections_;
};
} // namespace circle
