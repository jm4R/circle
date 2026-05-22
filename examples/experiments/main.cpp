#include <circle/application.hpp>
#include <circle/declarative.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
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
