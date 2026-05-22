#include <circle/application.hpp>
#include <circle/column.hpp>
#include <circle/declarative.hpp>
#include <circle/image.hpp>
#include <circle/mouse_area.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/row.hpp>
#include <circle/window.hpp>

using namespace circle;

COMPONENT(rectangle, dot)
{
    BODY(dot)
    {
        root->width = 22;
        root->height = 22;
        root->radius = 100;
        root->color = 0x202020;
    }
}
END;

const auto dice_gradient = gradient{gradient::horizontal,
                                    {
                                        {0.0, 0xe0e0e0},
                                        {0.8, color(0xc0, 0xc0, 0xc0, 0xe0)},
                                        {0.95, 0x909090},
                                    }};
const auto dice_gradient_hover = gradient{gradient::vertical,
                                          {
                                              {0.0, 0xffffff},
                                              {0.8, 0xdddddd},
                                              {0.95, 0xcccccc},
                                          }};
const auto transparent_gradient =
    gradient{gradient::vertical,
             {
                 {0.0, color(0xe8, 0xe8, 0xe8, 0xc0)},
                 {0.8, color(0xc0, 0xc0, 0xc0, 0x60)}, // TODO
                 {0.95, 0x909090},
             }};

COMPONENT(rectangle, panel)
{
    DECLARE(image, img);

    BODY(panel)
    {
        root->color = 0x802020;

        CHILD(rectangle, area1)
        {
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            obj.height = 134;
            obj.color = 0x0000ff;

            CHILD(row, dices)
            {
                obj.spacing = BIND((root->img->width, w), w / 10);
                obj.padding = 10;

                CHILD(rectangle, solid)
                {
                    obj.width = 100;
                    obj.height = 114;
                    obj.radius = 25;
                    obj.color = circle::color(255, 255, 255, 255);
                    obj.antialiasing = true;
                }

                CHILD(rectangle, transparent)
                {
                    obj.width = 100;
                    obj.height = 114;
                    obj.radius = 25;
                    obj.color = circle::color(255, 255, 255, 128);
                    obj.antialiasing = true;
                    // obj.border_color, circle::color(255, 255, 255, 128));
                }

                CHILD(rectangle, bordered)
                {
                    obj.width = 100;
                    obj.height = 114;
                    obj.radius = 25;
                    obj.color = circle::color(255, 255, 255, 50);
                    obj.antialiasing = true;
                    obj.border_color = circle::color(255, 255, 255, 70);
                    obj.border_width = 3;
                }

                CHILD(rectangle, bordered_gradient)
                {
                    obj.width = 100;
                    obj.height = 114;
                    obj.radius = 10;
                    obj.gradient = transparent_gradient;
                    obj.antialiasing = true;
                }

                COMPONENT(rectangle, dice)
                {
                    BODY(dice)
                    {
                        obj.width = 114;
                        obj.height = 114;
                        obj.radius = 14;
                        obj.border_color = argb(0xa0'00'00'00);
                        obj.border_width = 1;
                        CHILD(mouse_area, mouse)
                        {
                            anchors.fill(parent);
                        }
                        obj.gradient =
                            BIND((mouse->contains_mouse, cm),
                                 cm ? dice_gradient_hover : dice_gradient);
                    }
                }
                END;

                CHILD(dice, dice1)
                {
                    CHILD(dot, d1)
                    {
                        anchors.center_in(parent);
                    }
                }

                CHILD(dice, dice2)
                {
                    CHILD(dot, d1)
                    {
                        anchors.set_left(dice2, anchors::left);
                        anchors.set_bottom(dice2, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d2)
                    {
                        anchors.set_right(dice2, anchors::right);
                        anchors.set_top(dice2, anchors::top);
                        anchors.margins = 14;
                    }
                }

                CHILD(dice, dice3)
                {
                    CHILD(dot, d1)
                    {
                        anchors.set_left(dice3, anchors::left);
                        anchors.set_bottom(dice3, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d2)
                    {
                        anchors.set_right(dice3, anchors::right);
                        anchors.set_top(dice3, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d3)
                    {
                        anchors.center_in(dice3);
                    }
                }

                CHILD(dice, dice4)
                {
                    CHILD(dot, d1)
                    {
                        anchors.set_left(dice4, anchors::left);
                        anchors.set_bottom(dice4, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d2)
                    {
                        anchors.set_right(dice4, anchors::right);
                        anchors.set_top(dice4, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d3)
                    {
                        anchors.set_left(dice4, anchors::left);
                        anchors.set_top(dice4, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d4)
                    {
                        anchors.set_right(dice4, anchors::right);
                        anchors.set_bottom(dice4, anchors::bottom);
                        anchors.margins = 14;
                    }
                }

                CHILD(dice, dice5)
                {
                    CHILD(dot, d1)
                    {
                        anchors.set_left(dice5, anchors::left);
                        anchors.set_bottom(dice5, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d2)
                    {
                        anchors.set_right(dice5, anchors::right);
                        anchors.set_top(dice5, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d3)
                    {
                        anchors.set_left(dice5, anchors::left);
                        anchors.set_top(dice5, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d4)
                    {
                        anchors.set_right(dice5, anchors::right);
                        anchors.set_bottom(dice5, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d5)
                    {
                        anchors.center_in(dice5);
                    }
                }

                CHILD(dice, dice6)
                {
                    CHILD(dot, d1)
                    {
                        anchors.set_left(dice6, anchors::left);
                        anchors.set_bottom(dice6, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d2)
                    {
                        anchors.set_right(dice6, anchors::right);
                        anchors.set_top(dice6, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d3)
                    {
                        anchors.set_left(dice6, anchors::left);
                        anchors.set_top(dice6, anchors::top);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d4)
                    {
                        anchors.set_right(dice6, anchors::right);
                        anchors.set_bottom(dice6, anchors::bottom);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d5)
                    {
                        anchors.set_left(dice6, anchors::left);
                        anchors.set_vertical_center(dice6,
                                                    anchors::vertical_center);
                        anchors.margins = 14;
                    }

                    CHILD(dot, d6)
                    {
                        anchors.set_right(dice6, anchors::right);
                        anchors.set_vertical_center(dice6,
                                                    anchors::vertical_center);
                        anchors.margins = 14;
                    }
                }

                CHILD(image, img)
                {
                    obj.source = "test.png";
                }
            }
        }
    }
};

int main(int argc, char* args[])

{
    using namespace circle;

    application app;
    window window{800, 400};

    // rectangle
    auto r1 = window.content_item->add<panel>();
    r1->anchors.fill(r1->parent);

    window.show();
    app.exec();
    return 0;
}