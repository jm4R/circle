#include <circle/application.hpp>
#include <circle/declarative.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_shadow.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>

using namespace circle;

COMPONENT(rectangle, panel)
{
    property<std::string> label;

    DECLARE(rectangle, content_out);

    BODY(panel)
    {
        CHILD(rectangle, top)
        {
            top->width = BIND_EQ(parent->width);
            top->height = 40;
            top->color = argb(0xa0202030);
            top->radius_top_left = 30;
            top->radius_bottom_left = 0;
            top->radius_top_right = 6;

            CHILD(text, txt)
            {
                anchors.center_in(parent);
                txt->value = BIND_EQ(root->label);
                txt->font.pixel_size = parent->radius_top_left;
            }

            CHILD(mouse_area, mouse)
            {
                anchors.fill(parent);
                mouse->clicked += [root]() mutable {
                    root->content_out->height =
                        root->content_out->height == 0 ? 250 : 0;
                };
            }
        }

        CHILD(rectangle, content_out)
        {
            anchors.set_top(top, anchors::bottom);
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            content_out->color = 0x404040;
            content_out->height = 250;
            content_out->border_color = 0x505050;
            content_out->border_width = 2;
        }
    }
};

vector_model<std::string> g_items({"One", "Two", "Three", "Four", "Five"});

COMPONENT(rectangle, list_panel)
{
    BODY(list_panel)
    {
        obj.color = 0x303030;
        CHILD(row, list)
        {
            anchors.center_in(parent);
            obj.spacing = 30;

            CHILDREN(g_items, text)
            {
                obj.value = BIND_EQ(model);
                obj.color = 0xbbbbbb;
                obj.font.pixel_size = 32;
                obj.scale = 0.5f;
                obj.rotation = 90.f;
                obj.opacity = 0.2f;
            };
        }
    }
};


int main(int argc, char* args[])
{
    using namespace circle;

    application app;
    window window{800, 400};
    auto r1 = window.content_item->add<panel>();
    r1->anchors.fill(r1->parent);
    r1->label = "MONDAY";

    auto r2 = window.content_item->add<list_panel>();
    r2->x = 400;
    //r2->width = 300;
    r2->height = 200;
    r2->anchors.center_in(r2->parent);
    r2->radius = 10;
    r2->z = 2;

    auto r2_shadow = window.content_item->add<rectangular_shadow>();
    r2_shadow->anchors.fill(r2);
    r2_shadow->radius = BIND_EQ(r2->radius);
    r2_shadow->blur = 24;
    r2_shadow->spread = 4;
    r2_shadow->offset_y = 8;
    r2_shadow->color = argb(0x70000000);
    r2_shadow->z = 1;

    window.show();
    app.exec();
    return 0;
}
