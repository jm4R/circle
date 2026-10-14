#include <circle/application.hpp>
#include <circle/column.hpp>
#include <circle/column_layout.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/double_spin_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/password_field.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/progress_bar.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/scroll_indicator.hpp>
#include <circle/controls/separator.hpp>
#include <circle/controls/slider.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/stack_view.hpp>
#include <circle/controls/switch_control.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/declarative.hpp>
#include <circle/drag.hpp>
#include <circle/drag_handler.hpp>
#include <circle/drop_area.hpp>
#include <circle/multi_effect.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_shadow.hpp>
#include <circle/row_layout.hpp>
#include <circle/shortcut.hpp>
#include <circle/tap_handler.hpp>
#include <circle/window.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace circle;

namespace {

void fill_layout(item& value)
{
    value.layout().fill_width = true;
    value.layout().fill_height = true;
}

ptr<item> make_stack_page(std::string title, std::uint32_t background)
{
    auto page = make_ptr<item>();
    auto panel = page->add<rectangle>();
    panel->anchors.fill(panel->parent);
    panel->color = argb(background);
    panel->radius = 8;
    auto caption = page->add<label>();
    caption->value = std::move(title);
    caption->font.pixel_size = 22;
    caption->anchors.center_in(caption->parent);
    return page;
}

std::string describe_drop(const drag_event& event)
{
    if (event.has_urls())
    {
        std::string result = "Files:";
        for (const auto& url : event.urls())
        {
            result += "\n" + url;
        }
        return result;
    }
    if (event.has_text())
    {
        return "Text: " + event.text();
    }
    return "Dropped without data";
}

} // namespace

COMPONENT(column_layout, buttons_page)
{
    BODY(buttons_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "Buttons and selection controls";
            obj.font.pixel_size = 20;
        }
        CHILD(row_layout, buttons)
        {
            obj.layout().fill_width = true;
            obj.layout().fill_height = false;
            obj.spacing = 12;
            CHILD(button, normal)
            {
                obj.text = "Button";
            }
            CHILD(button, flat)
            {
                obj.text = "Flat";
                obj.flat = true;
            }
            CHILD(button, highlighted)
            {
                obj.text = "Highlighted";
                obj.highlighted = true;
            }
            CHILD(button, checkable)
            {
                obj.text = "Checkable";
                obj.checkable = true;
                obj.checked = true;
            }
            CHILD(button, disabled)
            {
                obj.text = "Disabled";
                obj.enabled = false;
            }
        }
        CHILD(separator, section_separator)
        {
            obj.layout().fill_width = true;
        }
        CHILD(row_layout, selection_groups)
        {
            fill_layout(obj);
            obj.spacing = 16;
            CHILD(group_box, choices)
            {
                obj.title = "CheckBox and RadioButton";
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                auto content = obj.content_item->add<column>();
                content->anchors.fill(content->parent);
                content->spacing = 12;
                auto checked = content->add<check_box>();
                checked->text = "Checked option";
                checked->checked = true;
                auto unchecked = content->add<check_box>();
                unchecked->text = "Unchecked option";
                auto disabled = content->add<check_box>();
                disabled->text = "Disabled option";
                disabled->enabled = false;
                auto first = content->add<radio_button>();
                first->text = "First radio choice";
                first->group = "gallery-choice";
                first->checked = true;
                auto second = content->add<radio_button>();
                second->text = "Second radio choice";
                second->group = "gallery-choice";
            }
            CHILD(group_box, switches)
            {
                obj.title = "Switch";
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                auto content = obj.content_item->add<column>();
                content->anchors.fill(content->parent);
                content->spacing = 14;
                auto off = content->add<switch_control>();
                off->text = "Off";
                auto on = content->add<switch_control>();
                on->text = "On";
                on->checked = true;
                auto disabled = content->add<switch_control>();
                disabled->text = "Disabled";
                disabled->enabled = false;
            }
        }
    }
};

COMPONENT(column_layout, inputs_page)
{
    BODY(inputs_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "Text, numeric and range inputs";
            obj.font.pixel_size = 20;
        }
        CHILD(row_layout, input_columns)
        {
            fill_layout(obj);
            obj.spacing = 24;
            CHILD(column_layout, text_inputs)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 12;
                CHILD(label, section)
                {
                    obj.value = "Text fields";
                    obj.font.bold = true;
                }
                CHILD(text_field, empty_field)
                {
                    obj.placeholder_text = "TextField placeholder";
                    obj.layout().fill_width = true;
                }
                CHILD(text_field, filled_field)
                {
                    obj.text = "Editable text";
                    obj.layout().fill_width = true;
                }
                CHILD(text_field, read_only_field)
                {
                    obj.text = "Read-only text";
                    obj.read_only = true;
                    obj.layout().fill_width = true;
                }
                CHILD(password_field, password)
                {
                    obj.placeholder_text = "PasswordField";
                    obj.layout().fill_width = true;
                }
                CHILD(combo_box, combo)
                {
                    obj.model = std::vector<std::string>{
                        "ComboBox", "Second option", "Third option"};
                    obj.layout().fill_width = true;
                }
                CHILD(scroll_area, notes)
                {
                    fill_layout(obj);
                    obj.layout().minimum_height = 96;
                    auto area = obj.add_content<text_area>();
                    area->placeholder_text = "TextArea placeholder";
                    area->wrap_mode = text_edit::word_wrap;
                }
            }
            CHILD(column_layout, numeric_inputs)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 12;
                CHILD(label, section)
                {
                    obj.value = "Spin boxes and sliders";
                    obj.font.bold = true;
                }
                CHILD(spin_box, integer_spin)
                {
                    obj.from = -20;
                    obj.to = 20;
                    obj.value = -3;
                    obj.layout().fill_width = true;
                }
                CHILD(double_spin_box, floating_spin)
                {
                    obj.from = -10.0;
                    obj.to = 10.0;
                    obj.value = 3.14;
                    obj.step_size = 0.25;
                    obj.decimals = 2;
                    obj.layout().fill_width = true;
                }
                CHILD(slider, horizontal_slider)
                {
                    obj.from = 0;
                    obj.to = 100;
                    obj.value = 42;
                    obj.step_size = 1;
                    obj.layout().fill_width = true;
                }
                CHILD(label, slider_value)
                {
                    obj.value =
                        BIND((horizontal_slider->value, value),
                             std::string{"Slider value: "} +
                                 std::to_string(static_cast<int>(value)));
                }
                CHILD(slider, vertical_slider)
                {
                    obj.orientation = slider::vertical;
                    obj.from = 0;
                    obj.to = 10;
                    obj.value = 6;
                    obj.height = 150;
                    obj.layout().alignment = align_hcenter;
                }
            }
        }
    }
};

COMPONENT(column_layout, feedback_page)
{
    DECLARE(scroll_indicator, feedback_indicator);
    DECLARE(scroll_bar, feedback_bar);
    DECLARE(scroll_area, feedback_scroll);

    BODY(feedback_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "Progress and scrolling";
            obj.font.pixel_size = 20;
        }
        CHILD(row_layout, feedback_columns)
        {
            fill_layout(obj);
            obj.spacing = 24;
            CHILD(column_layout, progress_column)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 14;
                CHILD(label, progress_title)
                {
                    obj.value = "ProgressBar";
                    obj.font.bold = true;
                }
                CHILD(slider, progress_slider)
                {
                    obj.from = 0;
                    obj.to = 100;
                    obj.value = 64;
                    obj.layout().fill_width = true;
                }
                CHILD(progress_bar, progress)
                {
                    obj.from = 0;
                    obj.to = 100;
                    obj.value = BIND_EQ(progress_slider->value);
                    obj.layout().fill_width = true;
                }
                CHILD(progress_bar, busy)
                {
                    obj.indeterminate = true;
                    obj.layout().fill_width = true;
                }
                CHILD(label, indicator_title)
                {
                    obj.value = "ScrollIndicator";
                    obj.font.bold = true;
                }
                CHILD(scroll_indicator, horizontal_indicator)
                {
                    obj.orientation =
                        scroll_indicator::orientation_t::horizontal;
                    obj.position = 0.25f;
                    obj.size = 0.35f;
                    obj.minimum_size = 0.1f;
                    obj.active = true;
                    obj.layout().fill_width = true;
                }
                CHILD(row_layout, indicator_row)
                {
                    fill_layout(obj);
                    obj.spacing = 24;
                    CHILD(scroll_indicator, feedback_indicator)
                    {
                        obj.active = true;
                        obj.layout().fill_height = true;
                    }
                    CHILD(label, indicator_hint)
                    {
                        obj.value = "Follows the ScrollArea;\n"
                                    "shows position only";
                        obj.layout().alignment = align_vcenter;
                    }
                }
                CHILD(label, bar_title)
                {
                    obj.value = "ScrollBar";
                    obj.font.bold = true;
                }
                CHILD(row_layout, bar_row)
                {
                    fill_layout(obj);
                    obj.spacing = 24;
                    CHILD(scroll_bar, feedback_bar)
                    {
                        obj.orientation = scroll_bar::vertical;
                        obj.layout().fill_height = true;
                    }
                    CHILD(label, bar_hint)
                    {
                        obj.value = "Follows the ScrollArea;\n"
                                    "drag it to scroll the list";
                        obj.layout().alignment = align_vcenter;
                    }
                }
            }
            CHILD(column_layout, scrolling_column)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 10;
                CHILD(label, scroll_title)
                {
                    obj.value = "ScrollArea (wheel or drag the bar)";
                    obj.font.bold = true;
                }
                CHILD(scroll_area, feedback_scroll)
                {
                    fill_layout(obj);
                    obj.content_width = 420;
                    obj.content_height = 760;
                    obj.vertical_scroll_bar_policy = scroll_bar::always_on;
                    auto content = obj.add_content<column>();
                    content->width = 400;
                    content->padding = 12;
                    content->spacing = 16;
                    for (int index = 1; index <= 14; ++index)
                    {
                        auto entry = content->add<button>();
                        entry->width = 360;
                        entry->text =
                            "Scrollable item " + std::to_string(index);
                        entry->flat = index % 2 == 0;
                    }

                    auto area_bar = obj.vertical_scroll_bar();
                    root->feedback_indicator->position =
                        BIND_EQ(area_bar->position);
                    root->feedback_indicator->size = BIND_EQ(area_bar->size);
                    root->feedback_bar->size = BIND_EQ(area_bar->size);
                    root->feedback_bar->position = *area_bar->position;
                    area_bar->position.value_changed() += [root]() mutable {
                        root->feedback_bar->position =
                            *root->feedback_scroll->vertical_scroll_bar()
                                 ->position;
                    };
                    root->feedback_bar->position.value_changed() +=
                        [root]() mutable {
                            root->feedback_scroll->vertical_scroll_bar()
                                ->position = *root->feedback_bar->position;
                        };
                }
            }
        }
    }
};

COMPONENT(column_layout, navigation_page)
{
    DECLARE(dialog, sample_dialog);

    BODY(navigation_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "TabBar, StackView and overlay controls";
            obj.font.pixel_size = 20;
        }
        CHILD(row_layout, navigation_columns)
        {
            fill_layout(obj);
            obj.spacing = 24;
            CHILD(column_layout, stack_column)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 12;
                CHILD(label, stack_title)
                {
                    obj.value = "StackView";
                    obj.font.bold = true;
                }
                CHILD(stack_view, pages)
                {
                    fill_layout(obj);
                    obj.push(make_stack_page("Stack page 1", 0xff3f6f8f));
                }
                CHILD(label, stack_status)
                {
                    obj.value =
                        BIND((pages->depth, depth),
                             std::string{"Depth: "} + std::to_string(depth));
                }
                CHILD(row_layout, stack_actions)
                {
                    obj.layout().fill_width = true;
                    obj.layout().fill_height = false;
                    obj.spacing = 12;
                    CHILD(button, push_page)
                    {
                        obj.text = "Push page";
                        obj.layout().fill_width = true;
                        obj.clicked += [pages]() mutable {
                            const int number = *pages->depth + 1;
                            const std::uint32_t color =
                                number % 2 == 0 ? 0xff7b536f : 0xff4b7652;
                            pages->push(make_stack_page(
                                "Stack page " + std::to_string(number), color));
                        };
                    }
                    CHILD(button, pop_page)
                    {
                        obj.text = "Pop page";
                        obj.layout().fill_width = true;
                        obj.clicked += [pages]() mutable { pages->pop(); };
                    }
                }
            }
            CHILD(column_layout, overlay_column)
            {
                fill_layout(obj);
                obj.layout().horizontal_stretch_factor = 1;
                obj.spacing = 12;
                CHILD(label, overlay_title)
                {
                    obj.value = "Popup, Menu, Dialog and ToolTip";
                    obj.font.bold = true;
                }
                CHILD(menu, sample_menu)
                {
                    obj.add_item("New")->shortcut = "Ctrl+N";
                    obj.add_item("Open")->shortcut = "Ctrl+O";
                    obj.add_item("Save")->shortcut = "Ctrl+S";
                }
                CHILD(button, menu_button)
                {
                    obj.text = "Open Menu";
                    obj.layout().fill_width = true;
                    obj.clicked += [sample_menu, menu_button]() mutable {
                        sample_menu->open_below(*menu_button);
                    };
                }
                CHILD(popup, sample_popup)
                {
                    obj.width = 260;
                    obj.height = 96;
                    CHILD(label, popup_label)
                    {
                        obj.value = "A plain Popup in Overlay";
                        obj.x = 16;
                        obj.y = 16;
                    }
                    CHILD(button, close_popup)
                    {
                        obj.text = "Close";
                        obj.x = 16;
                        obj.y = 48;
                        obj.clicked +=
                            [sample_popup]() mutable { sample_popup->close(); };
                    }
                }
                CHILD(button, popup_button)
                {
                    obj.text = "Open Popup";
                    obj.layout().fill_width = true;
                    obj.clicked += [sample_popup, popup_button]() mutable {
                        sample_popup->open_below(*popup_button);
                    };
                }
                CHILD(dialog, sample_dialog)
                {
                    obj.title = "Example dialog";
                    obj.standard_buttons = dialog::ok | dialog::cancel;
                    obj.modal = true;
                    auto content = *obj.content_item;
                    auto dialog_label = content->add<label>();
                    dialog_label->value =
                        "Dialog is centered in the window Overlay.";
                    dialog_label->x = 8;
                    dialog_label->y = 12;
                }
                CHILD(button, dialog_button)
                {
                    obj.text = "Open Dialog";
                    obj.layout().fill_width = true;
                    obj.clicked +=
                        [sample_dialog]() mutable { sample_dialog->open(); };
                }
                CHILD(tool_tip, tip)
                {
                    obj.delay = 0;
                    obj.timeout = 2500;
                }
                CHILD(button, tip_button)
                {
                    obj.text = "Show ToolTip";
                    obj.layout().fill_width = true;
                    obj.clicked += [tip, tip_button]() mutable {
                        tip->show_below("Overlay ToolTip", *tip_button);
                    };
                }
                CHILD(separator, overlay_separator)
                {
                    obj.layout().fill_width = true;
                }
                CHILD(label, tab_hint)
                {
                    obj.value = "The gallery itself is a working TabBar.\n"
                                "Each tab preserves its page state.";
                }
            }
        }
    }
};

COMPONENT(column_layout, events_page)
{
    BODY(events_page)
    {
        obj.spacing = 16;
        CHILD(label, heading)
        {
            obj.value = "RowLayout, ColumnLayout and input handlers";
            obj.font.pixel_size = 20;
        }
        CHILD(label, layout_hint)
        {
            obj.value = "The buttons fill available width in a 1:2:1 "
                        "ratio.";
        }
        CHILD(row_layout, stretch_demo)
        {
            obj.layout().fill_width = true;
            obj.layout().fill_height = false;
            obj.spacing = 10;
            CHILD(button, first)
            {
                obj.text = "1 part";
                obj.layout().fill_width = true;
                obj.layout().horizontal_stretch_factor = 1;
            }
            CHILD(button, second)
            {
                obj.text = "2 parts";
                obj.highlighted = true;
                obj.layout().fill_width = true;
                obj.layout().horizontal_stretch_factor = 2;
            }
            CHILD(button, third)
            {
                obj.text = "1 part";
                obj.layout().fill_width = true;
                obj.layout().horizontal_stretch_factor = 1;
            }
        }
        CHILD(separator, event_separator)
        {
            obj.layout().fill_width = true;
        }
        CHILD(label, gesture_status)
        {
            obj.value = "TapHandler: tap or drag the button";
        }
        CHILD(item, gesture_area)
        {
            obj.layout().fill_width = true;
            obj.layout().preferred_height = 110;
            CHILD(button, gesture_target)
            {
                obj.x = 0;
                obj.y = 12;
                obj.width = 150;
                obj.text = "Tap or drag me";
                obj.highlighted = true;
                CHILD(tap_handler, gesture_tap)
                {
                    obj.tapped += [gesture_status]() mutable {
                        gesture_status->value = "TapHandler: tapped";
                    };
                }
                CHILD(drag_handler, gesture_drag)
                {
                    obj.x_axis.minimum = 0;
                    obj.x_axis.maximum = 700;
                    obj.y_axis.enabled = false;
                    obj.active.value_changed() +=
                        [gesture_status,
                         gesture_target](bool dragging) mutable {
                            const auto x = static_cast<int>(*gesture_target->x);
                            gesture_status->value =
                                dragging
                                    ? "DragHandler: dragging"
                                    : "DragHandler: x = " + std::to_string(x);
                        };
                }
            }
        }
        CHILD(group_box, feature_summary)
        {
            obj.title = "Window features";
            fill_layout(obj);
            auto content = obj.content_item->add<column>();
            content->anchors.fill(content->parent);
            content->spacing = 12;
            auto shortcut_note = content->add<label>();
            shortcut_note->value =
                "Shortcut: press Ctrl+D to toggle the window "
                "theme.";
            auto screen_note = content->add<label>();
            screen_note->value = "Screen: live display information is shown in "
                                 "the header.";
            auto layout_note = content->add<label>();
            layout_note->value = "Layout: this gallery uses RowLayout and "
                                 "ColumnLayout.";
        }
    }
};

COMPONENT(drop_area, drop_box)
{
    property<std::string> title;
    DECLARE(label, status);

    BODY(drop_box)
    {
        obj.dropped += [root](drag_event& event) mutable {
            event.accept_proposed_action();
            root->status->value = describe_drop(event);
        };
        CHILD(rectangle, frame)
        {
            anchors.fill(parent);
            obj.radius = 8;
            obj.border_width = 2;
            obj.border_color =
                BIND((root->contains_drag, inside),
                     inside ? argb(0xff2f6fdf) : argb(0xffb8c0cc));
            obj.color = BIND((root->contains_drag, inside),
                             inside ? argb(0x332f6fdf) : argb(0x00000000));
        }
        CHILD(label, caption)
        {
            obj.value = BIND_EQ(root->title);
            obj.font.bold = true;
            obj.x = 12;
            obj.y = 10;
        }
        CHILD(label, status)
        {
            obj.value = "Nothing dropped yet";
            obj.wrap_mode = text::word_wrap;
            obj.x = 12;
            obj.y = 36;
            obj.width = BIND((root->width, width), width - 24);
        }
    }
};

COMPONENT(rectangle, drag_tile)
{
    property<std::string> caption;
    property<point> home;

    BODY(drag_tile)
    {
        obj.width = 96;
        obj.height = 40;
        obj.radius = 6;
        obj.color = argb(0xff2f6fdf);
        auto& tile_drag = obj.attached<drag>();
        tile_drag.keys = {"tile"};
        tile_drag.hot_spot = point{48, 20};
        CHILD(label, text)
        {
            obj.value = BIND_EQ(root->caption);
            obj.color = argb(0xffffffff);
            anchors.center_in(parent);
        }
        CHILD(drag_handler, handler)
        {
            obj.active.value_changed() += [root](bool dragging) mutable {
                auto& tile_drag = root->attached<drag>();
                if (dragging)
                {
                    tile_drag.mime_data =
                        mime_data_map{{"text/plain", *root->caption}};
                    tile_drag.start();
                    return;
                }
                if (tile_drag.drop() == drop_action::ignore)
                {
                    root->x = root->home->x;
                    root->y = root->home->y;
                }
            };
        }
    }
};

COMPONENT(column_layout, dnd_page)
{
    BODY(dnd_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "Drag, DropArea and drops from other applications";
            obj.font.pixel_size = 20;
        }
        CHILD(label, hint)
        {
            obj.value = "Drag a tile onto a box; it returns home when no box "
                        "accepts it. Box A only accepts the \"tile\" key.";
        }
        CHILD(item, board)
        {
            obj.layout().fill_width = true;
            obj.layout().preferred_height = 220;
            CHILD(drop_box, box_a)
            {
                obj.title = "Box A (keys: tile)";
                obj.keys = {"tile"};
                obj.width = 260;
                obj.height = 220;
            }
            CHILD(drop_box, box_b)
            {
                obj.title = "Box B (any drag)";
                obj.x = 500;
                obj.width = 260;
                obj.height = 220;
            }
            CHILD(drag_tile, first_tile)
            {
                obj.caption = "Tile 1";
                obj.home = point{330, 50};
                obj.x = 330;
                obj.y = 50;
            }
            CHILD(drag_tile, second_tile)
            {
                obj.caption = "Tile 2";
                obj.home = point{330, 130};
                obj.x = 330;
                obj.y = 130;
            }
        }
        CHILD(drop_box, external_box)
        {
            obj.title = "Drop files or text from other applications here";
            fill_layout(obj);
        }
    }
};

COMPONENT(column_layout, shadows_page)
{
    ptr<multi_effect> title_shadow = make_ptr<multi_effect>();
    ptr<multi_effect> combo_shadow = make_ptr<multi_effect>();

    BODY(shadows_page)
    {
        obj.spacing = 14;
        CHILD(label, heading)
        {
            obj.value = "RectangularShadow and MultiEffect shadows";
            obj.font.pixel_size = 20;
        }
        CHILD(row_layout, examples)
        {
            obj.layout().fill_width = true;
            obj.layout().fill_height = false;
            obj.spacing = 48;
            CHILD(column_layout, rectangular_column)
            {
                obj.layout().alignment = align_top;
                obj.spacing = 12;
                CHILD(label, rectangular_title)
                {
                    obj.value = "RectangularShadow under a control";
                    obj.font.bold = true;
                }
                CHILD(item, rectangular_stage)
                {
                    obj.layout().preferred_width = 320;
                    obj.layout().preferred_height = 240;
                    CHILD(button, raised_button)
                    {
                        obj.text = "Raised button";
                        obj.x = 40;
                        obj.y = 16;
                    }
                    CHILD(rectangular_shadow, button_shadow)
                    {
                        anchors.fill(raised_button);
                        obj.z = -1;
                        obj.radius = 4;
                        obj.blur = 10;
                        obj.offset_y = 3;
                        obj.color = argb(0x50000000);
                    }
                    CHILD(rectangle, card)
                    {
                        obj.x = 40;
                        obj.y = 80;
                        obj.width = 240;
                        obj.height = 96;
                        obj.radius = 10;
                        obj.color = argb(0xffffffff);
                        CHILD(label, card_text)
                        {
                            obj.value = "A card with a soft,\nwide shadow";
                            obj.x = 16;
                            obj.y = 16;
                        }
                    }
                    CHILD(rectangular_shadow, card_shadow)
                    {
                        anchors.fill(card);
                        obj.z = -1;
                        obj.radius = BIND_EQ(card->radius);
                        obj.blur = 24;
                        obj.spread = 2;
                        obj.offset_y = 8;
                        obj.color = argb(0x40000000);
                    }
                }
            }
            CHILD(column_layout, effect_column)
            {
                obj.layout().alignment = align_top;
                obj.spacing = 12;
                CHILD(label, effect_title)
                {
                    obj.value = "MultiEffect on an item layer";
                    obj.font.bold = true;
                }
                CHILD(item, effect_stage)
                {
                    obj.layout().preferred_width = 320;
                    obj.layout().preferred_height = 240;
                    CHILD(label, shadowed_title)
                    {
                        obj.value = "Circle";
                        obj.font.pixel_size = 48;
                        obj.font.bold = true;
                        obj.x = 40;
                        obj.y = 8;
                        root->title_shadow->shadow_enabled = true;
                        root->title_shadow->shadow_blur = 0.4f;
                        root->title_shadow->shadow_opacity = 0.45f;
                        root->title_shadow->shadow_horizontal_offset = 3;
                        root->title_shadow->shadow_vertical_offset = 4;
                        root->title_shadow->padding_rect = rect{0, 0, 3, 4};
                        obj.layer.enabled = true;
                        obj.layer.effect = root->title_shadow;
                    }
                    CHILD(combo_box, shadowed_combo)
                    {
                        obj.model = std::vector<std::string>{
                            "Still interactive", "Second option",
                            "Third option"};
                        obj.x = 40;
                        obj.y = 110;
                        obj.width = 240;
                        root->combo_shadow->shadow_enabled = true;
                        root->combo_shadow->shadow_blur = 0.5f;
                        root->combo_shadow->shadow_opacity = 0.35f;
                        root->combo_shadow->shadow_vertical_offset = 4;
                        root->combo_shadow->padding_rect = rect{0, 0, 0, 4};
                        obj.layer.enabled = true;
                        obj.layer.effect = root->combo_shadow;
                    }
                }
            }
        }
        CHILD(item, filler)
        {
            fill_layout(obj);
        }
    }
};

COMPONENT(item, gallery)
{
    property<bool> dark_theme;
    property<bool> animations_enabled{true};
    DECLARE(label, shortcut_status);
    DECLARE(label, screen_status);
    DECLARE(tab_bar, tabs);
    DECLARE(navigation_page, navigation);

    BODY(gallery)
    {
        CHILD(column_layout, shell)
        {
            anchors.fill(parent);
            anchors.margins = 20;
            obj.spacing = 12;

            CHILD(row_layout, header)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = false;
                obj.layout().preferred_height = 42;
                obj.spacing = 16;
                CHILD(label, title)
                {
                    obj.value = "Circle widget gallery";
                    obj.font.pixel_size = 26;
                    obj.layout().fill_width = true;
                    obj.layout().alignment = align_vcenter;
                }
                CHILD(label, screen_status)
                {
                    obj.value = "Screen: waiting for window";
                    obj.layout().alignment = align_vcenter;
                }
                CHILD(button, theme_toggle)
                {
                    obj.width = 168;
                    obj.text = BIND((root->dark_theme, dark),
                                    std::string{dark ? "Use light theme"
                                                     : "Use dark theme"});
                    obj.clicked += SLOT
                    {
                        root->dark_theme = !*root->dark_theme;
                    };
                }
                CHILD(button, motion_toggle)
                {
                    obj.width = 176;
                    obj.text = BIND((root->animations_enabled, enabled),
                                    std::string{enabled ? "Disable animations"
                                                        : "Enable animations"});
                    obj.clicked += SLOT
                    {
                        root->animations_enabled = !*root->animations_enabled;
                    };
                }
            }

            CHILD(tab_bar, tabs)
            {
                obj.layout().fill_width = true;
                obj.spacing = 4;
                obj.add_tab("Buttons");
                obj.add_tab("Inputs");
                obj.add_tab("Feedback");
                obj.add_tab("Navigation");
                obj.add_tab("Layouts & events");
                obj.add_tab("Drag & drop");
                obj.add_tab("Shadows");
            }
            CHILD(separator, top_separator)
            {
                obj.layout().fill_width = true;
            }

            CHILD(item, page_host)
            {
                fill_layout(obj);
                obj.clip = true;

                CHILD(buttons_page, buttons)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 0);
                }

                CHILD(inputs_page, inputs)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 1);
                }

                CHILD(feedback_page, feedback)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 2);
                }

                CHILD(navigation_page, navigation)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 3);
                }

                CHILD(events_page, events)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 4);
                }

                CHILD(dnd_page, dnd)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 5);
                }

                CHILD(shadows_page, shadows)
                {
                    anchors.fill(parent);
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 6);
                }
            }

            CHILD(label, shortcut_status)
            {
                obj.value = "Shortcut: Ctrl+D toggles the window theme";
                obj.layout().fill_width = true;
            }
        }
    }
};

int main()
{
    application application;
    circle::window main_window{980, 720};
    auto view = main_window.content_item->add<gallery>();
    view->anchors.fill(view->parent);
    view->navigation->sample_dialog->anchors.center_in(main_window.overlay);

    auto apply_theme = [&] {
        auto selected = *view->dark_theme ? dark_theme() : light_theme();
        selected.animations_enabled = *view->animations_enabled;
        main_window.theme = selected;
    };
    view->dark_theme.value_changed() += apply_theme;
    view->animations_enabled.value_changed() += apply_theme;

    auto theme_shortcut = make_ptr<shortcut>(main_window);
    theme_shortcut->sequence = "Ctrl+D";
    theme_shortcut->activated.connect([&] {
        view->dark_theme = !*view->dark_theme;
        view->shortcut_status->value =
            "Shortcut: Ctrl+D activated - theme changed";
    });

    auto update_screen = [&] {
        const auto& screen = main_window.screen;
        const auto name = screen.name->empty() ? std::string{"unnamed display"}
                                               : *screen.name;
        view->screen_status->value = "Screen: " + name + " (" +
                                     std::to_string(*screen.width) + " x " +
                                     std::to_string(*screen.height) + ")";
    };
    main_window.screen.name.value_changed() += update_screen;
    main_window.screen.width.value_changed() += update_screen;
    main_window.screen.height.value_changed() += update_screen;
    update_screen();

    main_window.show();
    return application.exec();
}
