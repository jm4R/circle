// A small plain-text editor built from the QML-style text controls:
// text_area in a scroll_area, text_field for the title and search, and the
// editing API (undo/redo, clipboard, selection, UTF-16 positions).

#include <circle/application.hpp>
#include <circle/column_layout.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/separator.hpp>
#include <circle/controls/switch_control.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/declarative.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/row_layout.hpp>
#include <circle/utils/utf8.hpp>
#include <circle/window.hpp>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

using namespace circle;

namespace {

const char* const sample_text =
    "Circle text editor\n"
    "\n"
    "This document is a text_area inside a scroll_area. Like a QML TextArea "
    "in a ScrollView, it follows the viewport width, keeps the cursor "
    "visible while you type and paints its background over the viewport.\n"
    "\n"
    "Try the keyboard: arrows, Home/End, Page Up/Down, Ctrl+arrows for "
    "words, Shift to select, Ctrl+Z/Ctrl+Y, Ctrl+X/C/V, Enter and Tab.\n"
    "\tTabs advance to tab stops.\n"
    "Double-click selects a word, triple-click selects a paragraph.\n"
    "\n"
    "Positions count UTF-16 code units, like QML: zażółć gęślą jaźń.";

// Line and column of the cursor, both one-based, in UTF-16 code units.
// It runs on every cursor and selection change, so it avoids scanning the
// whole document: get_text() maps positions through the editor's index and
// only the text before the cursor is searched for line breaks.
std::string status_text(const text_area& document)
{
    const auto before = document.get_text(0, *document.cursor_position);
    std::size_t line = 1;
    const char* next = before.data();
    const char* const end = before.data() + before.size();
    while ((next = static_cast<const char*>(
                std::memchr(next, '\n', static_cast<std::size_t>(end - next)))))
    {
        ++line;
        ++next;
    }
    const auto line_start = before.rfind('\n');
    const auto column = utf8::utf16_length(
        before.substr(line_start == std::string::npos ? 0 : line_start + 1));
    auto result = "Line " + std::to_string(line) + ", column " +
                  std::to_string(column + 1) + "  |  " +
                  std::to_string(*document.line_count) + " lines, " +
                  std::to_string(*document.length) + " characters";
    const int selected = *document.selection_end - *document.selection_start;
    if (selected > 0)
    {
        result += "  |  " + std::to_string(selected) + " selected";
    }
    return result;
}

void fill_width(item& value)
{
    value.layout().fill_width = true;
}

void fill_row(item& value)
{
    value.layout().fill_width = true;
    value.layout().fill_height = false;
}

} // namespace

COMPONENT(item, text_editor_demo)
{
    property<bool> dark_theme;
    tracking_ptr<text_area> document;

private:
    DECLARE(text_field, title);
    DECLARE(label, modified_marker);
    DECLARE(button, undo_button);
    DECLARE(button, redo_button);
    DECLARE(button, cut_button);
    DECLARE(button, copy_button);
    DECLARE(button, paste_button);
    DECLARE(combo_box, wrap_choice);
    DECLARE(switch_control, read_only_switch);
    DECLARE(text_field, search);
    DECLARE(label, search_status);
    DECLARE(label, status);

    // Buttons take focus when pressed; hand it back to the document so the
    // user can keep typing.
    void run_on_document(void (text_area::*action)())
    {
        ((*document).*action)();
        document->focus = true;
    }

    void find_next()
    {
        const auto& needle = *search->text;
        const auto& haystack = *document->text;
        if (needle.empty())
        {
            search_status->value = "";
            return;
        }
        const auto from =
            utf8::byte_offset_for_utf16(haystack, *document->selection_end);
        auto found = haystack.find(needle, from);
        if (found == std::string::npos)
        {
            found = haystack.find(needle);
        }
        if (found == std::string::npos)
        {
            search_status->value = "No match";
            return;
        }
        document->select(utf8::utf16_length(haystack, found),
                         utf8::utf16_length(haystack, found + needle.size()));
        search_status->value =
            "Match at position " + std::to_string(*document->selection_start);
    }

public:
    BODY(text_editor_demo)
    {
        CHILD(column_layout, shell)
        {
            anchors.fill(parent);
            anchors.margins = 16;
            obj.spacing = 10;

            CHILD(row_layout, header)
            {
                fill_row(obj);
                obj.spacing = 12;
                CHILD(text_field, title)
                {
                    fill_width(obj);
                    obj.placeholder_text = "Document title";
                    obj.text = "Untitled";
                    obj.font.pixel_size = 18;
                    obj.accepted += SLOT
                    {
                        root->document->focus = true;
                    };
                }
                CHILD(label, modified_marker)
                {
                    obj.layout().alignment = align_vcenter;
                }
                CHILD(button, theme_toggle)
                {
                    obj.text = "Toggle theme";
                    obj.clicked += SLOT
                    {
                        root->dark_theme = !root->dark_theme;
                    };
                }
            }

            CHILD(row_layout, toolbar)
            {
                fill_row(obj);
                obj.spacing = 8;
                CHILD(button, undo_button)
                {
                    obj.text = "Undo";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::undo);
                    };
                }
                CHILD(button, redo_button)
                {
                    obj.text = "Redo";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::redo);
                    };
                }
                CHILD(button, cut_button)
                {
                    obj.text = "Cut";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::cut);
                    };
                }
                CHILD(button, copy_button)
                {
                    obj.text = "Copy";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::copy);
                    };
                }
                CHILD(button, paste_button)
                {
                    obj.text = "Paste";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::paste);
                    };
                }
                CHILD(button, select_all_button)
                {
                    obj.text = "Select all";
                    obj.clicked += SLOT
                    {
                        root->run_on_document(&text_area::select_all);
                    };
                }
                CHILD(item, spacer)
                {
                    fill_width(obj);
                }
                CHILD(combo_box, wrap_choice)
                {
                    obj.model = std::vector<std::string>{
                        "No wrap", "Word wrap", "Wrap anywhere", "Wrap"};
                    obj.current_index = 1;
                }
                CHILD(switch_control, read_only_switch)
                {
                    obj.text = "Read-only";
                }
            }

            CHILD(scroll_area, document_view)
            {
                fill_width(obj);
                obj.layout().fill_height = true;
                auto document = obj.add_content<text_area>();
                document->placeholder_text = "Start typing…";
                document->persistent_selection = true;
                document->text = sample_text;
                root->document = document;
            }

            CHILD(row_layout, search_bar)
            {
                fill_row(obj);
                obj.spacing = 8;
                CHILD(text_field, search)
                {
                    obj.layout().preferred_width = 260;
                    obj.placeholder_text = "Find (Enter for next match)";
                    obj.accepted += SLOT
                    {
                        root->find_next();
                    };
                    obj.text_edited += SLOT
                    {
                        root->search_status->value = "";
                    };
                }
                CHILD(button, find_button)
                {
                    obj.text = "Find next";
                    obj.clicked += SLOT
                    {
                        root->find_next();
                    };
                }
                CHILD(label, search_status)
                {
                    fill_width(obj);
                    obj.layout().alignment = align_vcenter;
                }
            }

            CHILD(separator, status_separator)
            {
                fill_width(obj);
            }
            CHILD(label, status)
            {
                fill_width(obj);
            }
        }

        auto& document = *root->document;
        document.wrap_mode =
            BIND((root->wrap_choice->current_index, index),
                 static_cast<text_edit::wrap_mode_t>(std::max(0, index)));
        document.read_only = BIND((root->read_only_switch->checked, on), on);
        root->undo_button->enabled = BIND((document.can_undo, can), can);
        root->redo_button->enabled = BIND((document.can_redo, can), can);
        root->copy_button->enabled =
            BIND((document.selected_text, selected), !selected.empty());
        root->cut_button->enabled =
            BIND((document.selected_text, selected), (document.read_only, ro),
                 !selected.empty() && !ro);
        root->paste_button->enabled = BIND((document.can_paste, can), can);
        auto update_status = [root]() mutable {
            root->status->value = status_text(*root->document);
        };
        document.cursor_position.value_changed() += update_status;
        document.selection_start.value_changed() += update_status;
        document.selection_end.value_changed() += update_status;
        document.line_count.value_changed() += update_status;
        document.length.value_changed() += update_status;
        update_status();
        document.text.value_changed() +=
            [root]() mutable { root->modified_marker->value = "Modified"; };
        document.focus = true;
    }
};

int main()
{
    application application;
    circle::window main_window{860, 620};
    auto view = main_window.content_item->add<text_editor_demo>();
    view->anchors.fill(view->parent);
    view->dark_theme.value_changed() += [&](bool dark) {
        main_window.theme = dark ? dark_theme() : light_theme();
    };
    main_window.show();
    return application.exec();
}
