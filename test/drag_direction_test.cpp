#include <catch2/catch.hpp>
#include <circle/drag_handler.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
void pointer(scene& view, pointer_device_type device, pointer_event_type type,
             float x, float y)
{
    pointer_event e;
    e.device = device;
    e.type = type;
    e.position = {x, y};
    e.button = mouse_button::left;
    e.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                    : mouse_buttons::left;
    view.send_pointer_event(e);
}
} // namespace
TEST_CASE("Drag recognition respects enabled direction and per-axis threshold",
          "[input][drag-direction]")
{
    struct scenario
    {
        int mode;
        point first, second;
        bool active_first, active_second;
    };
    const scenario cases[] = {{0, {12, 80}, {24, 100}, false, false},
                              {0, {80, 12}, {90, 24}, true, true},
                              {0, {11, 11}, {20, 20}, true, true},
                              {0, {8, 80}, {9, 90}, false, false},
                              {1, {80, 12}, {100, 24}, false, false},
                              {1, {12, 80}, {24, 90}, true, true},
                              {1, {11, 11}, {20, 20}, true, true},
                              {2, {8, 8}, {16, 16}, false, true},
                              {2, {10, 0}, {11, 0}, false, true},
                              {0, {12, 80}, {90, 20}, false, true}};
    const int index = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9);
    const auto device =
        GENERATE(pointer_device_type::mouse, pointer_device_type::touch);
    const auto& test = cases[index];
    runtime host;
    scene view{500, 500};
    auto tile = view.content_item()->add<rectangle>();
    tile->x = tile->y = 90;
    tile->width = 90;
    tile->height = 70;
    auto drag = tile->add<drag_handler>();
    drag->drag_threshold = 10;
    drag->x_axis.enabled = test.mode != 1;
    drag->y_axis.enabled = test.mode != 0;
    pointer(view, device, pointer_event_type::press, 135, 125);
    pointer(view, device, pointer_event_type::move, 135 + test.first.x,
            125 + test.first.y);
    CHECK(*drag->active == test.active_first);
    CHECK(*tile->x ==
          90 + (test.active_first && test.mode != 1 ? test.first.x : 0));
    CHECK(*tile->y ==
          90 + (test.active_first && test.mode != 0 ? test.first.y : 0));
    pointer(view, device, pointer_event_type::move, 135 + test.second.x,
            125 + test.second.y);
    CHECK(*drag->active == test.active_second);
    CHECK(*tile->x ==
          90 + (test.active_second && test.mode != 1 ? test.second.x : 0));
    CHECK(*tile->y ==
          90 + (test.active_second && test.mode != 0 ? test.second.y : 0));
    pointer(view, device, pointer_event_type::release, 135 + test.second.x,
            125 + test.second.y);
    CHECK_FALSE(drag->active);
    CHECK(*drag->active_translation == point{});
    const point persistent{
        test.active_first && test.mode != 1 ? test.second.x : 0.f,
        test.active_first && test.mode != 0 ? test.second.y : 0.f};
    CHECK(*drag->persistent_translation == persistent);
}
