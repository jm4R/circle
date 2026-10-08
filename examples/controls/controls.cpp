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
#include <circle/drag_handler.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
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

} // namespace

COMPONENT(item, gallery)
{
    property<bool> dark_theme;
    property<bool> animations_enabled{true};

private:
    ptr<tap_handler> gesture_tap;
    ptr<drag_handler> gesture_drag;
    ptr<shortcut> theme_shortcut;

    DECLARE(button, theme_toggle);
    DECLARE(button, motion_toggle);
    DECLARE(label, gesture_status);
    DECLARE(label, shortcut_status);
    DECLARE(label, screen_status);
    DECLARE(tab_bar, tabs);
    DECLARE(scroll_indicator, feedback_indicator);
    DECLARE(scroll_bar, feedback_bar);
    DECLARE(scroll_area, feedback_scroll);
    DECLARE(dialog, sample_dialog);

    void toggle_theme()
    {
        dark_theme = !dark_theme;
        theme_toggle->text = dark_theme ? "Use light theme" : "Use dark theme";
    }

    void toggle_motion()
    {
        animations_enabled = !animations_enabled;
        motion_toggle->text =
            animations_enabled ? "Disable animations" : "Enable animations";
    }

public:
    void install_window_features(circle::window& owner)
    {
        auto self = tracking_from_this<gallery>();
        sample_dialog->anchors.center_in(owner.overlay);
        theme_shortcut = make_ptr<shortcut>(owner);
        theme_shortcut->sequence = "Ctrl+D";
        theme_shortcut->activated.connect([self]() mutable {
            if (!self)
            {
                return;
            }
            self->toggle_theme();
            self->shortcut_status->value =
                "Shortcut: Ctrl+D activated - theme changed";
        });

        auto update_screen = [self, &owner]() mutable {
            if (!self)
            {
                return;
            }
            const auto name = owner.screen.name->empty()
                                  ? std::string{"unnamed display"}
                                  : *owner.screen.name;
            self->screen_status->value =
                "Screen: " + name + " (" + std::to_string(*owner.screen.width) +
                " x " + std::to_string(*owner.screen.height) + ")";
        };
        owner.screen.name.value_changed().connect(update_screen);
        owner.screen.width.value_changed().connect(update_screen);
        owner.screen.height.value_changed().connect(update_screen);
        update_screen();
    }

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
                    obj.text = "Use dark theme";
                    obj.clicked += SLOT
                    {
                        root->toggle_theme();
                    };
                }
                CHILD(button, motion_toggle)
                {
                    obj.width = 176;
                    obj.text = "Disable animations";
                    obj.clicked += SLOT
                    {
                        root->toggle_motion();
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
            }
            CHILD(separator, top_separator)
            {
                obj.layout().fill_width = true;
            }

            CHILD(item, page_host)
            {
                fill_layout(obj);
                obj.clip = true;

                CHILD(column_layout, buttons_page)
                {
                    anchors.fill(parent);
                    obj.spacing = 14;
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 0);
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

                CHILD(column_layout, inputs_page)
                {
                    anchors.fill(parent);
                    obj.spacing = 14;
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 1);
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
                                    "ComboBox", "Second option",
                                    "Third option"};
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
                                             std::to_string(
                                                 static_cast<int>(value)));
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

                CHILD(column_layout, feedback_page)
                {
                    anchors.fill(parent);
                    obj.spacing = 14;
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 2);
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
                                obj.value =
                                    "ScrollArea (wheel or drag the bar)";
                                obj.font.bold = true;
                            }
                            CHILD(scroll_area, feedback_scroll)
                            {
                                fill_layout(obj);
                                obj.content_width = 420;
                                obj.content_height = 760;
                                obj.vertical_scroll_bar_policy =
                                    scroll_bar::always_on;
                                auto content = obj.add_content<column>();
                                content->width = 400;
                                content->padding = 12;
                                content->spacing = 16;
                                for (int index = 1; index <= 14; ++index)
                                {
                                    auto entry = content->add<button>();
                                    entry->width = 360;
                                    entry->text = "Scrollable item " +
                                                  std::to_string(index);
                                    entry->flat = index % 2 == 0;
                                }

                                auto area_bar = obj.vertical_scroll_bar();
                                root->feedback_indicator->position =
                                    BIND_EQ(area_bar->position);
                                root->feedback_indicator->size =
                                    BIND_EQ(area_bar->size);
                                root->feedback_bar->size =
                                    BIND_EQ(area_bar->size);
                                root->feedback_bar->position =
                                    *area_bar->position;
                                area_bar->position.value_changed() +=
                                    [root]() mutable {
                                        root->feedback_bar->position =
                                            *root->feedback_scroll
                                                 ->vertical_scroll_bar()
                                                 ->position;
                                    };
                                root->feedback_bar->position.value_changed() +=
                                    [root]() mutable {
                                        root->feedback_scroll
                                            ->vertical_scroll_bar()
                                            ->position =
                                            *root->feedback_bar->position;
                                    };
                            }
                        }
                    }
                }

                CHILD(column_layout, navigation_page)
                {
                    anchors.fill(parent);
                    obj.spacing = 14;
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 3);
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
                                obj.push(make_stack_page("Stack page 1",
                                                         0xff3f6f8f));
                            }
                            CHILD(label, stack_status)
                            {
                                obj.value = BIND((pages->depth, depth),
                                                 std::string{"Depth: "} +
                                                     std::to_string(depth));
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
                                            number % 2 == 0 ? 0xff7b536f
                                                            : 0xff4b7652;
                                        pages->push(make_stack_page(
                                            "Stack page " +
                                                std::to_string(number),
                                            color));
                                    };
                                }
                                CHILD(button, pop_page)
                                {
                                    obj.text = "Pop page";
                                    obj.layout().fill_width = true;
                                    obj.clicked +=
                                        [pages]() mutable { pages->pop(); };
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
                                obj.clicked +=
                                    [sample_menu, menu_button]() mutable {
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
                                    obj.clicked += [sample_popup]() mutable {
                                        sample_popup->close();
                                    };
                                }
                            }
                            CHILD(button, popup_button)
                            {
                                obj.text = "Open Popup";
                                obj.layout().fill_width = true;
                                obj.clicked +=
                                    [sample_popup, popup_button]() mutable {
                                        sample_popup->open_below(*popup_button);
                                    };
                            }
                            CHILD(dialog, sample_dialog)
                            {
                                obj.title = "Example dialog";
                                auto dialog_label =
                                    obj.content_item->add<label>();
                                dialog_label->value =
                                    "Dialog is centered in the window Overlay.";
                                dialog_label->x = 8;
                                dialog_label->y = 12;
                            }
                            CHILD(button, dialog_button)
                            {
                                obj.text = "Open Dialog";
                                obj.layout().fill_width = true;
                                obj.clicked += [sample_dialog]() mutable {
                                    sample_dialog->open();
                                };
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
                                    tip->show_below("Overlay ToolTip",
                                                    *tip_button);
                                };
                            }
                            CHILD(separator, overlay_separator)
                            {
                                obj.layout().fill_width = true;
                            }
                            CHILD(label, tab_hint)
                            {
                                obj.value =
                                    "The gallery itself is a working TabBar.\n"
                                    "Each tab preserves its page state.";
                            }
                        }
                    }
                }

                CHILD(column_layout, events_page)
                {
                    anchors.fill(parent);
                    obj.spacing = 16;
                    obj.visible = BIND((root->tabs->current_index, selected),
                                       selected == 4);
                    CHILD(label, heading)
                    {
                        obj.value =
                            "RowLayout, ColumnLayout and input handlers";
                        obj.font.pixel_size = 20;
                    }
                    CHILD(label, layout_hint)
                    {
                        obj.value =
                            "The buttons fill available width in a 1:2:1 "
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
                        }
                        root->gesture_tap =
                            make_ptr<tap_handler>(*gesture_target);
                        root->gesture_tap->tapped.connect(
                            [gesture_status]() mutable {
                                gesture_status->value = "TapHandler: tapped";
                            });
                        root->gesture_drag =
                            make_ptr<drag_handler>(*gesture_target);
                        root->gesture_drag->x_axis.minimum = 0;
                        root->gesture_drag->x_axis.maximum = 700;
                        root->gesture_drag->y_axis.enabled = false;
                        root->gesture_drag->active.value_changed().connect(
                            [root, gesture_target]() mutable {
                                if (!root || !gesture_target)
                                {
                                    return;
                                }
                                if (*root->gesture_drag->active)
                                {
                                    root->gesture_status->value =
                                        "DragHandler: dragging";
                                    return;
                                }
                                root->gesture_status->value =
                                    "DragHandler: x = " +
                                    std::to_string(
                                        static_cast<int>(*gesture_target->x));
                            });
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
                        screen_note->value =
                            "Screen: live display information is shown in "
                            "the header.";
                        auto layout_note = content->add<label>();
                        layout_note->value =
                            "Layout: this gallery uses RowLayout and "
                            "ColumnLayout.";
                    }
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
    view->dark_theme.value_changed() += [&](bool dark) {
        auto selected = dark ? dark_theme() : light_theme();
        selected.animations_enabled = *view->animations_enabled;
        main_window.theme = selected;
    };
    view->animations_enabled.value_changed() += [&](bool enabled) {
        auto selected = *view->dark_theme ? dark_theme() : light_theme();
        selected.animations_enabled = enabled;
        main_window.theme = selected;
    };
    view->install_window_features(main_window);
    main_window.show();
    return application.exec();
}
