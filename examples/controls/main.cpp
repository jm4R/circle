#include <circle/application.hpp>
#include <circle/button.hpp>
#include <circle/check_box.hpp>
#include <circle/column.hpp>
#include <circle/combo_box.hpp>
#include <circle/declarative.hpp>
#include <circle/dialog.hpp>
#include <circle/drag_handler.hpp>
#include <circle/group_box.hpp>
#include <circle/label.hpp>
#include <circle/menu.hpp>
#include <circle/password_field.hpp>
#include <circle/progress_bar.hpp>
#include <circle/radio_button.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/row.hpp>
#include <circle/separator.hpp>
#include <circle/shortcut.hpp>
#include <circle/slider.hpp>
#include <circle/spin_box.hpp>
#include <circle/switch_control.hpp>
#include <circle/tab_bar.hpp>
#include <circle/tap_handler.hpp>
#include <circle/text_field.hpp>
#include <circle/tool_tip.hpp>
#include <circle/window.hpp>

#include <string>
#include <vector>

using namespace circle;

COMPONENT(column, gallery)
{
    property<bool> dark_theme;

private:
    ptr<tap_handler> gesture_tap;
    ptr<drag_handler> gesture_drag;
    ptr<shortcut> theme_shortcut;

    DECLARE(button, theme_toggle);
    DECLARE(label, gesture_status);
    DECLARE(label, shortcut_status);
    DECLARE(label, screen_status);

    void toggle_theme()
    {
        dark_theme = !dark_theme;
        theme_toggle->text = dark_theme ? "Use light theme" : "Use dark theme";
    }

public:
    void install_window_features(circle::window& owner)
    {
        auto self = tracking_from_this<gallery>();
        theme_shortcut = make_ptr<shortcut>(owner);
        theme_shortcut->sequence = "Ctrl+D";
        theme_shortcut->activated.connect([self]() mutable {
            if (!self)
                return;
            self->toggle_theme();
            self->shortcut_status->value =
                "Ctrl+D activated - theme changed";
        });

        auto update_screen = [self, &owner]() mutable {
            if (!self)
                return;
            const auto name = owner.screen.name->empty()
                                  ? std::string{"unnamed display"}
                                  : *owner.screen.name;
            self->screen_status->value =
                "Screen: " + name + " (" +
                std::to_string(*owner.screen.width) + " x " +
                std::to_string(*owner.screen.height) + ")";
        };
        owner.screen.name.value_changed().connect(update_screen);
        owner.screen.width.value_changed().connect(update_screen);
        owner.screen.height.value_changed().connect(update_screen);
        update_screen();
    }

    BODY(gallery)
    {
        obj.padding = 24;
        obj.spacing = 14;

        CHILD(label, title)
        {
            obj.value = "Circle controls";
            obj.font.pixel_size = 24;
        }

        CHILD(row, top_buttons)
        {
            obj.spacing = 12;

            CHILD(button, primary)
            {
                obj.text = "Button";
            }

            CHILD(button, disabled)
            {
                obj.text = "Disabled";
                obj.enabled = false;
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
        }

        CHILD(row, button_variants)
        {
            obj.spacing = 12;

            CHILD(button, flat_button)
            {
                obj.width = 112;
                obj.text = "Flat button";
                obj.flat = true;
            }

            CHILD(button, highlighted_button)
            {
                obj.width = 132;
                obj.text = "Highlighted";
                obj.highlighted = true;
            }
        }

        CHILD(check_box, check)
        {
            obj.text = "Check box";
            obj.checked = true;
        }

        CHILD(row, radios)
        {
            obj.spacing = 12;

            CHILD(radio_button, radio_one)
            {
                obj.text = "First choice";
                obj.checked = true;
            }

            CHILD(radio_button, radio_two)
            {
                obj.text = "Second choice";
            }
        }

        CHILD(switch_control, toggle)
        {
            obj.text = "Switch";
        }

        CHILD(text_field, field)
        {
            obj.width = 300;
            obj.placeholder_text = "Type here";
        }

        CHILD(slider, range)
        {
            obj.width = 300;
            obj.from = 0;
            obj.to = 100;
            obj.value = 42;
        }

        CHILD(progress_bar, progress)
        {
            obj.width = 300;
            obj.from = 0;
            obj.to = 100;
            obj.value = BIND_EQ(range->value);
        }

        CHILD(progress_bar, busy_progress)
        {
            obj.width = 300;
            obj.indeterminate = true;
        }

        CHILD(item, gesture_area)
        {
            obj.width = 300;
            obj.height = 88;

            CHILD(label, gesture_status)
            {
                obj.value = "Tap or drag the button";
            }

            CHILD(button, gesture_target)
            {
                obj.x = 0;
                obj.y = 36;
                obj.width = 136;
                obj.text = "Tap or drag me";
                obj.highlighted = true;
            }

            root->gesture_tap = make_ptr<tap_handler>(*gesture_target);
            root->gesture_tap->tapped.connect([gesture_status]() mutable {
                gesture_status->value = "TapHandler: tapped";
            });

            root->gesture_drag = make_ptr<drag_handler>(*gesture_target);
            root->gesture_drag->x_axis.minimum = 0;
            root->gesture_drag->x_axis.maximum = 164;
            root->gesture_drag->y_axis.enabled = false;
            root->gesture_drag->active.value_changed().connect(
                [root, gesture_target]() mutable {
                    if (!root || !gesture_target)
                        return;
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

        CHILD(label, shortcut_status)
        {
            obj.value = "Shortcut: Ctrl+D toggles theme";
        }

        CHILD(label, screen_status)
        {
            obj.value = "Screen: waiting for window";
        }

        CHILD(combo_box, combo)
        {
            obj.width = 300;
            obj.model = std::vector<std::string>{
                "Combo box", "Second option", "Third option"};
        }

        CHILD(password_field, password)
        {
            obj.width = 300;
            obj.placeholder_text = "Password";
        }

        CHILD(spin_box, number)
        {
            obj.width = 180;
            obj.from = 0;
            obj.to = 10;
            obj.value = 3;
        }

        CHILD(tab_bar, tabs)
        {
            obj.add_tab("General");
            obj.add_tab("Advanced");
        }

        CHILD(separator, line)
        {
            obj.width = 300;
        }

        CHILD(group_box, group)
        {
            obj.width = 300;
            obj.title = "Grouped settings";

            auto grouped_check = obj.content_item->add<check_box>();
            grouped_check->anchors.set_left(obj.content_item, anchors::left);
            grouped_check->anchors.set_top(obj.content_item, anchors::top);
            grouped_check->text = "Option inside GroupBox";
        }

        CHILD(row, popups)
        {
            obj.spacing = 12;

            CHILD(menu, sample_menu)
            {
                obj.add_item("New")->shortcut = "Ctrl+N";
                obj.add_item("Open")->shortcut = "Ctrl+O";
                obj.add_item("Save")->shortcut = "Ctrl+S";
            }

            CHILD(button, menu_button)
            {
                obj.width = 138;
                obj.text = "Open menu";
                obj.clicked += [sample_menu, menu_button]() mutable {
                    sample_menu->open_below(*menu_button);
                };
            }

            CHILD(dialog, sample_dialog)
            {
                obj.title = "Example dialog";

                auto dialog_label = obj.content_item->add<label>();
                dialog_label->value =
                    "This dialog is rendered in the window overlay.";
            }

            CHILD(button, dialog_button)
            {
                obj.width = 138;
                obj.text = "Open dialog";
                obj.clicked += [sample_dialog, dialog_button]() mutable {
                    sample_dialog->open_below(*dialog_button);
                };
            }

            CHILD(tool_tip, tip)
            {
                obj.delay = 0;
            }

            CHILD(button, tip_button)
            {
                obj.width = 138;
                obj.text = "Show tooltip";
                obj.clicked += [tip, tip_button]() mutable {
                    tip->show_below("Overlay tooltip", *tip_button);
                };
            }
        }
    }
};

int main()
{
    application application;
    circle::window main_window{420, 1080};

    auto view = main_window.content_item->add<gallery>();

    view->dark_theme.value_changed() += [&](bool dark) {
        main_window.theme = dark ? dark_theme() : light_theme();
    };
    view->install_window_features(main_window);

    main_window.show();
    return application.exec();
}
