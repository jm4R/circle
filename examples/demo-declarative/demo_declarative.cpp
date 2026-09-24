// Two clickable dice built with Circle's declarative COMPONENT/CHILD DSL.
// Each face is a plain item whose visibility is bound to the die's current
// value, so "rolling" is just cycling that value while a face flips to
// match - the same mechanism that would drive any state-dependent view.
#include <circle/application.hpp>
#include <circle/declarative.hpp>
#include <circle/mouse_area.hpp>
#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/row.hpp>
#include <circle/text.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include <cstdlib>
#include <ctime>
#include <string>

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
};

const auto dice_gradient = gradient{gradient::horizontal,
                                    {
                                        {0.0, 0xe0e0e0},
                                        {0.8, color(0xc0, 0xc0, 0xc0, 0xe0)},
                                        {0.95, 0x909090},
                                    }};

COMPONENT(rectangle, die)
{
    property<int> value{1};
    property<bool> rolling{false};

private:
    // Bound directly to this die's own rotation; spins while rolling.
    ptr<number_animation> spin{make_ptr<number_animation>(rotation)};
    circle::timer roll_timer;
    int ticks_left{};

    void roll()
    {
        if (*rolling)
            return;
        rolling = true;
        ticks_left = 10;
        spin->start();
        roll_timer.start();
    }

public:
    BODY(die)
    {
        obj.width = 114;
        obj.height = 114;
        obj.radius = 14;
        obj.border_color = argb(0xa0'00'00'00);
        obj.border_width = 1;
        obj.gradient = dice_gradient;

        root->spin->from = 0;
        root->spin->to = 360;
        root->spin->duration = 300;
        root->spin->loops = -1;
        root->spin->easing = easing::linear;

        root->roll_timer.interval = 90;
        root->roll_timer.repeat = true;
        root->roll_timer.triggered.connect([root]() mutable {
            if (!root)
                return;
            root->value = 1 + std::rand() % 6;
            if (--root->ticks_left <= 0)
            {
                root->roll_timer.stop();
                root->spin->stop();
                root->rotation = 0;
                root->rolling = false;
            }
        });

        CHILD(item, face1)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 1);
            CHILD(dot, d1) { anchors.center_in(parent); }
        }
        CHILD(item, face2)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 2);
            CHILD(dot, d1)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d2)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
        }
        CHILD(item, face3)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 3);
            CHILD(dot, d1)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d2)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d3) { anchors.center_in(parent); }
        }
        CHILD(item, face4)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 4);
            CHILD(dot, d1)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d2)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d3)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d4)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
        }
        CHILD(item, face5)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 5);
            CHILD(dot, d1)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d2)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d3)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d4)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d5) { anchors.center_in(parent); }
        }
        CHILD(item, face6)
        {
            obj.anchors.fill(parent);
            obj.visible = BIND((root->value, v), v == 6);
            CHILD(dot, d1)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d2)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d3)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_top(parent, anchors::top);
                anchors.margins = 14;
            }
            CHILD(dot, d4)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_bottom(parent, anchors::bottom);
                anchors.margins = 14;
            }
            CHILD(dot, d5)
            {
                anchors.set_left(parent, anchors::left);
                anchors.set_vertical_center(parent, anchors::vertical_center);
                anchors.margins = 14;
            }
            CHILD(dot, d6)
            {
                anchors.set_right(parent, anchors::right);
                anchors.set_vertical_center(parent, anchors::vertical_center);
                anchors.margins = 14;
            }
        }

        CHILD(mouse_area, mouse)
        {
            anchors.fill(parent);
            mouse->clicked += SLOT { root->roll(); };
        }
    }
};

COMPONENT(item, dice_table)
{
    DECLARE(die, left_die);
    DECLARE(die, right_die);

    BODY(dice_table)
    {
        CHILD(text, title)
        {
            anchors.set_top(parent, anchors::top);
            anchors.set_horizontal_center(parent, anchors::horizontal_center);
            obj.value = "Click a die to roll it";
            obj.font.pixel_size = 22;
            obj.color = 0xf2f5f7;
        }

        CHILD(row, dice)
        {
            anchors.center_in(parent);
            obj.spacing = 40;
            CHILD(die, left_die) {}
            CHILD(die, right_die) {}
        }

        CHILD(text, total)
        {
            anchors.set_bottom(parent, anchors::bottom);
            anchors.set_horizontal_center(parent, anchors::horizontal_center);
            obj.font.pixel_size = 20;
            obj.color = 0xaeb7c5;
            obj.value = BIND((root->left_die->value, a),
                             (root->right_die->value, b),
                             "Total: " + std::to_string(a + b));
        }
    }
};

int main()
{
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    application app;
    window window{520, 320};

    auto background = window.content_item->add<rectangle>();
    background->anchors.fill(background->parent);
    background->color = 0x171b26;

    auto table = window.content_item->add<dice_table>();
    table->anchors.fill(table->parent);
    table->anchors.margins = 24;

    window.show();
    return app.exec();
}
