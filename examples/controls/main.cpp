#include <circle/application.hpp>
#include <circle/button.hpp>
#include <circle/check_box.hpp>
#include <circle/combo_box.hpp>
#include <circle/label.hpp>
#include <circle/progress_bar.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/radio_button.hpp>
#include <circle/slider.hpp>
#include <circle/switch_control.hpp>
#include <circle/text_field.hpp>
#include <circle/window.hpp>

#include <string>
#include <vector>

using namespace circle;

int main()
{
    application application;
    circle::window gallery{520, 560};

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

    gallery.show();
    return application.exec();
}
