#include <circle/application.hpp>
#include <circle/declarative.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>

using namespace circle;

COMPONENT(item, panel)
{
    property<std::string> label;

    DECLARE(rectangle, content_out);

    BODY(panel)
    {
        CHILD(rectangle, top)
        {
            top->width = BIND_EQ(parent->width);
            top->height = 40;
            top->color = 0x606070;
            top->radius = 12;

            CHILD(rectangle, corners)
            {
                anchors.set_bottom(parent, anchors::bottom);
                anchors.set_left(parent, anchors::left);
                anchors.set_right(parent, anchors::right);
                corners->width = BIND_EQ(parent->width);
                corners->height = BIND((parent->height, h), h / 2);
                corners->color = BIND_EQ(top->color);
            }

            CHILD(text, txt)
            {
                anchors.center_in(parent);
                txt->value = BIND_EQ(label);
                txt->font.pixel_size = 20;
            }

            CHILD(mouse_area, mouse)
            {
                anchors.fill(parent);
                mouse->clicked += [&] {
                    content_out->height = content_out->height == 0 ? 250 : 0;
                };
            }
        }

        CHILD(rectangle, content_out)
        {
            anchors.set_top(top, anchors::bottom);
            // anchors.set_bottom(parent, anchors::bottom);
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            content_out->color = 0x505050;
            content_out->height = 250;

            CHILD(rectangle, content)
            {
                anchors.margins = 2;
                anchors.fill(parent);
                content->color = 0x404040;
            }
        }
    }
}
END;

int main(int argc, char* args[])
{
    using namespace circle;

    application app;
    window window{800, 400};
    auto r1 = window.content_item->add<panel>();
    r1->anchors.fill(r1->parent);
    r1->label = "MONDAY";

    window.show();
    app.exec();
    return 0;
}
