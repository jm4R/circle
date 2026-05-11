#include <circle/application.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>

int main(int argc, char* args[])
{
    using namespace circle;

    application app;
    window window{560, 340};

    // szare tło
    auto bg = window.content_item->add<rectangle>();
    bg->anchors.fill(bg->parent);
    bg->color = color{0x88, 0x88, 0x88};

    // lewy: biały fill + czerwony border (border_width=20)
    auto left = bg->add<rectangle>();
    left->x = 40;
    left->y = 80;
    left->width = 200;
    left->height = 100;
    left->color = color{255, 255, 255, 128};
    left->border_color = color{255, 0, 0, 128};
    left->border_width = 10;
    left->radius = 15;
    left->antialiasing = true;

    auto label_left = bg->add<text>();
    label_left->x = 40;
    label_left->y = 50;
    label_left->value = "color + border";
    label_left->color = color{128, 0, 0};
    label_left->font.underline = true;
    label_left->font.strikeout = true;
    label_left->font.bold = true;

    // prawy: transparent fill + czerwony border
    auto right = bg->add<rectangle>();
    right->x = 320;
    right->y = 80;
    right->width = 200;
    right->height = 100;
    right->color = color{0, 0, 0, 0};
    right->border_color = color{255, 0, 0, 128};
    right->border_width = 20;
    right->radius = 10;
    right->antialiasing = true;

    auto label_right = bg->add<text>();
    label_right->x = 320;
    label_right->y = 50;
    label_right->value = "transparent + border";
    label_right->color = color{255, 255, 255};

    window.show();
    app.exec();
    return 0;
}
