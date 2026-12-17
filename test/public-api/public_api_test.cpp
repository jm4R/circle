#include <circle/all.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/double_spin_box.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/drag.hpp>
#include <circle/pointer_handler.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/shape_path.hpp>

#include <iostream>
#include <stdexcept>

int main()
{
    try
    {
        circle::runtime host;
        circle::scene view{host, 128, 128};
        auto field = view.content_item()->add<circle::text_field>();
        field->text = "Shared library";
        auto area = view.content_item()->add<circle::text_area>();
        area->text = "Public headers";
        auto button = view.content_item()->add<circle::button>();
        button->text = "Button";
        auto number = view.content_item()->add<circle::double_spin_box>();
        number->value = 2.5;
        auto dialog = view.content_item()->add<circle::dialog>();
        dialog->standard_buttons = circle::dialog::ok | circle::dialog::cancel;
        circle::shape_path path{0, 0};
        path.add(circle::path_line{10, 10});
        circle::drag_event drop;
        drop.accept_proposed_action();
        const circle::handler_point point;
        if (!(point == circle::handler_point{}) ||
            circle::key_name(circle::key_code::tab).empty() ||
            !view.snapshot().read_pixels())
        {
            throw std::runtime_error("public API smoke check failed");
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
