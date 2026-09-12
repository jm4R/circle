#include <circle/application.hpp>
#include <circle/button.hpp>
#include <circle/check_box.hpp>
#include <circle/combo_box.hpp>
#include <circle/dialog.hpp>
#include <circle/group_box.hpp>
#include <circle/label.hpp>
#include <circle/menu.hpp>
#include <circle/password_field.hpp>
#include <circle/progress_bar.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/radio_button.hpp>
#include <circle/separator.hpp>
#include <circle/slider.hpp>
#include <circle/spin_box.hpp>
#include <circle/switch_control.hpp>
#include <circle/tab_bar.hpp>
#include <circle/text_field.hpp>
#include <circle/tool_tip.hpp>
#include <circle/window.hpp>

#include <string>
#include <vector>

using namespace circle;

int main()
{
    application application;
    circle::window gallery{520, 820};

    auto title = gallery.content_item->add<label>();
    title->x = 32;
    title->y = 24;
    title->value = "Circle controls";
    title->font.pixel_size = 24;

    auto theme_button = gallery.content_item->add<button>();
    theme_button->x = 320;
    theme_button->y = 20;
    theme_button->width = 168;
    theme_button->text = "Use dark theme";
    theme_button->clicked += [&gallery, theme_button, dark = false]() mutable {
        dark = !dark;
        gallery.theme = dark ? dark_theme() : light_theme();
        theme_button->text = dark ? "Use light theme" : "Use dark theme";
    };

    auto primary = gallery.content_item->add<button>();
    primary->x = 32;
    primary->y = 86;
    primary->text = "Button";

    auto disabled = gallery.content_item->add<button>();
    disabled->x = 132;
    disabled->y = 86;
    disabled->text = "Disabled";
    disabled->enabled = false;

    auto check = gallery.content_item->add<check_box>();
    check->x = 32;
    check->y = 144;
    check->text = "Check box";
    check->checked = true;

    auto radio_one = gallery.content_item->add<radio_button>();
    radio_one->x = 32;
    radio_one->y = 188;
    radio_one->text = "First choice";
    radio_one->checked = true;

    auto radio_two = gallery.content_item->add<radio_button>();
    radio_two->x = 180;
    radio_two->y = 188;
    radio_two->text = "Second choice";

    auto toggle = gallery.content_item->add<switch_control>();
    toggle->x = 32;
    toggle->y = 232;
    toggle->text = "Switch";

    auto field = gallery.content_item->add<text_field>();
    field->x = 32;
    field->y = 282;
    field->width = 300;
    field->placeholder_text = "Type here";

    auto range = gallery.content_item->add<slider>();
    range->x = 32;
    range->y = 350;
    range->width = 300;
    range->from = 0;
    range->to = 100;
    range->value = 42;

    auto progress = gallery.content_item->add<progress_bar>();
    progress->x = 32;
    progress->y = 390;
    progress->width = 300;
    progress->from = 0;
    progress->to = 100;
    progress->value = BIND_EQ(range->value);

    auto combo = gallery.content_item->add<combo_box>();
    combo->x = 32;
    combo->y = 430;
    combo->width = 300;
    combo->model = std::vector<std::string>{
        "Combo box", "Second option", "Third option"};

    auto password = gallery.content_item->add<password_field>();
    password->x = 32;
    password->y = 480;
    password->width = 300;
    password->placeholder_text = "Password";

    auto number = gallery.content_item->add<spin_box>();
    number->x = 32;
    number->y = 530;
    number->width = 180;
    number->from = 0;
    number->to = 10;
    number->value = 3;

    auto tabs = gallery.content_item->add<tab_bar>();
    tabs->x = 32;
    tabs->y = 580;
    tabs->add_tab("General");
    tabs->add_tab("Advanced");

    auto line = gallery.content_item->add<separator>();
    line->x = 32;
    line->y = 628;
    line->width = 456;

    auto group = gallery.content_item->add<group_box>();
    group->x = 32;
    group->y = 650;
    group->width = 456;
    group->height = 130;
    group->title = "Grouped settings";
    auto grouped_check = group->content_item->add<check_box>();
    grouped_check->x = 4;
    grouped_check->y = 8;
    grouped_check->text = "Option inside GroupBox";

    auto menu_button = gallery.content_item->add<button>();
    menu_button->x = 350;
    menu_button->y = 86;
    menu_button->width = 138;
    menu_button->text = "Open menu";
    auto sample_menu = gallery.content_item->add<menu>();
    sample_menu->add_item("New")->shortcut = "Ctrl+N";
    sample_menu->add_item("Open")->shortcut = "Ctrl+O";
    sample_menu->add_item("Save")->shortcut = "Ctrl+S";
    menu_button->clicked += [sample_menu, menu_button]() mutable {
        sample_menu->open_below(*menu_button);
    };

    auto dialog_button = gallery.content_item->add<button>();
    dialog_button->x = 350;
    dialog_button->y = 144;
    dialog_button->width = 138;
    dialog_button->text = "Open dialog";
    auto sample_dialog = gallery.content_item->add<dialog>();
    sample_dialog->title = "Example dialog";
    sample_dialog->anchors.center_in(gallery.overlay);
    auto dialog_label = sample_dialog->content_item->add<label>();
    dialog_label->value = "This dialog is rendered in the window overlay.";
    dialog_button->clicked += [sample_dialog]() mutable {
        sample_dialog->open();
    };

    auto tip_button = gallery.content_item->add<button>();
    tip_button->x = 350;
    tip_button->y = 202;
    tip_button->width = 138;
    tip_button->text = "Show tooltip";
    auto tip = gallery.content_item->add<tool_tip>();
    tip->delay = 0;
    tip_button->clicked += [tip, tip_button]() mutable {
        tip->show_below("Overlay tooltip", *tip_button);
    };

    gallery.show();
    return application.exec();
}
