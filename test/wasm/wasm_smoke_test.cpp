// Browser smoke test, run by emrun with the renderer ("opengl" or "raster")
// as its argument: renders a window, checks its pixels, clicks it through
// SDL's event queue, activates a button through its ARIA DOM mirror and exits
// via application::quit().

#include <circle/application.hpp>
#include <circle/column.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/slider.hpp>
#include <circle/flow.hpp>
#include <circle/grid.hpp>
#include <circle/loader.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/text.hpp>
#include <circle/timer.hpp>
#include <circle/tree_view.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

using namespace circle;

constexpr color idle_color{0x2060c0};
constexpr color clicked_color{0xc04020};
constexpr float probe_x = 100;
constexpr float probe_y = 80;

void check(bool condition, const char* failure)
{
    if (!condition)
    {
        std::printf("FAIL: %s\n", failure);
        std::fflush(stdout);
        emscripten_force_exit(EXIT_FAILURE);
    }
}

void check_loader_geometry()
{
    property<unit> natural_width{160}, content_width{190};
    trackable<loader> value;
    value->set_component<rectangle>([&](rectangle& child) {
        child.implicit_width = BIND_EQ(natural_width);
        child.implicit_height = 70;
        child.width = BIND_EQ(content_width);
        child.height = 90;
    });
    check(*value->width == 190 && *value->implicit_width == 190,
          "an unsized Loader lost the child's explicit width");
    natural_width = 210;
    check(*value->width == 190 && *value->implicit_width == 190,
          "child implicit width replaced its explicit width");
    content_width = 230;
    check(*value->width == 230 && *(*value->item)->width == 230,
          "Loader removed the child's width binding");
    value->width = 230;
    value->ensure_polished();
    check(*value->implicit_width == 210,
          "same-value Loader width was not treated as explicit");
    content_width = 240;
    check(*value->width == 230 && *(*value->item)->width == 240,
          "same-value Loader width prematurely removed the child binding");
    value->height = 120;
    check(*(*value->item)->width == 230 && *(*value->item)->height == 120 &&
              *value->implicit_width == 210 && *value->implicit_height == 70,
          "explicit Loader axes did not control child geometry independently");
    content_width = 250;
    check(*(*value->item)->width == 230,
          "Loader geometry failed to replace the child's width binding");
}

void check_loader_callback_lifetime()
{
    for (int mode = 0; mode < 4; ++mode)
    {
        auto outer = make_ptr<loader>();
        tracking_ptr<loader> inner;
        bool armed = false;
        int fires = 0;
        auto fire = [&](int cause) {
            if (armed && mode == cause)
            {
                armed = false;
                ++fires;
                outer->active = false;
            }
        };
        outer->set_component<loader>([&](loader& child) {
            inner = object::tracking_from(&child);
            child.active = false;
            child.implicit_width.value_changed() += [fire](unit value) mutable {
                if (value > 0)
                {
                    fire(0);
                }
            };
            child.item.value_changed() += [fire](item_ptr value) mutable {
                if (value)
                {
                    fire(1);
                }
            };
            child.progress.value_changed() += [fire](float value) mutable {
                if (value == 1)
                {
                    fire(2);
                }
            };
            child.status.value_changed() +=
                [fire](loader::status_t value) mutable {
                    if (value == loader::ready)
                    {
                        fire(3);
                    }
                };
        });
        for (int iteration = 0; iteration < 3; ++iteration)
        {
            outer->active = true;
            armed = true;
            check(bool(inner),
                  "Loader callback fixture did not create its inner Loader");
            inner->active = true;
            inner->set_component<rectangle>([](rectangle& child) {
                child.implicit_width = 160;
                child.implicit_height = 70;
            });
            check(!inner && !*outer->item && outer->status == loader::null &&
                      fires == iteration + 1 && *outer->progress == 1,
                  "Loader callback failed to destroy its owner safely");
        }
    }
}

void check_component_factory_lifetime()
{
    struct lifetime
    {
        int* destroyed;
        ~lifetime() { ++*destroyed; }
    };
    for (bool fail : {false, true})
    {
        int destroyed = 0, during = -1;
        ptr<component> owner;
        auto token = std::make_shared<lifetime>();
        token->destroyed = &destroyed;
        owner = make_ptr<component>([token = std::move(token), &owner,
                                     &destroyed, &during, fail]() -> ptr<item> {
            auto* observed = &during;
            auto* count = &destroyed;
            const bool should_fail = fail;
            owner = nullptr;
            *observed = *count;
            if (should_fail)
            {
                throw std::runtime_error("factory");
            }
            return ptr<item>{make_ptr<rectangle>()};
        });
        bool threw = false;
        ptr<item> result;
        try
        {
            result = owner->create();
        }
        catch (const std::runtime_error&)
        {
            threw = true;
        }
        check(during == 0 && destroyed == 1 && !owner,
              "Component released active factory captures before return");
        check(threw == fail && bool(result) == !fail,
              "Component changed its factory result or exception");
    }
}

void check_owning_pointer_replacement()
{
    auto owner = make_ptr<int>(7);
    tracking_ptr<int> previous = owner;
    int notifications = 0;
    owner.before_destroyed() += [&] { ++notifications; };
    owner = make_ptr<int>(9);
    check(!previous && notifications == 1 && *owner == 9,
          "same-type ptr replacement did not invalidate the old object");
    tracking_ptr<int> current = owner;
    auto* same = &owner;
    owner = std::move(*same);
    check(current && owner && *owner == 9,
          "self-move assignment destroyed an owning pointer");
    scene view{200, 100};
    auto visual = make_ptr<rectangle>();
    auto old_visual = object::tracking_from(visual.get());
    view.content_item()->add(old_visual);
    visual = make_ptr<rectangle>();
    check(!old_visual,
          "visual ptr replacement did not invalidate its observer");
    view.content_item()->polish_tree();
    check(view.content_item()->children().empty(),
          "polish did not remove the destroyed child's empty slot");
    view.content_item()->add(object::tracking_from(visual.get()));
    view.content_item()->polish_tree();
    check(view.content_item()->children().size() == 1,
          "visual ptr replacement broke later polish");
}

void check_repeater_model_callbacks()
{
    struct tile : item
    {
        property<int> index{-1}, value{0};
    };
    for (int mode = 0; mode < 4; ++mode)
    {
        trackable<vector_model<int>> model{{10, 20, 30}};
        auto target = make_ptr<row>();
        target->spacing = 8;
        auto head = target->add<rectangle>();
        head->width = 64;
        head->height = 52;
        auto rep = target->add<repeater<int>>();
        rep->set_target(target);
        auto tail = target->add<rectangle>();
        tail->width = 64;
        tail->height = 52;
        bool fired = false;
        int created = 0;
        rep->set_delegate<tile>(
            [&](tile& child, property<int>& index, property<int>& data) {
                child.width = 70;
                child.height = 52;
                child.index = BIND_EQ(index);
                child.value = BIND_EQ(data);
                ++created;
                if (!fired && *data == 10)
                {
                    fired = true;
                    if (mode == 0)
                    {
                        model->append(99);
                    }
                    else if (mode == 1)
                    {
                        model->insert(0, 99);
                    }
                    else if (mode == 2)
                    {
                        model->remove(1);
                    }
                    else
                    {
                        model->reset({70, 80});
                    }
                }
            });
        rep->set_model(model);
        target->polish_tree();
        const std::vector<int> expected =
            mode == 0   ? std::vector<int>{10, 20, 30, 99}
            : mode == 1 ? std::vector<int>{99, 10, 20, 30}
            : mode == 2 ? std::vector<int>{10, 30}
                        : std::vector<int>{70, 80};
        check(*rep->count == static_cast<int>(expected.size()) &&
                  created == (mode < 2    ? 4
                              : mode == 2 ? 2
                                          : 3),
              "Repeater created obsolete delegates during a model callback");
        for (int i = 0; i < static_cast<int>(expected.size()); ++i)
        {
            auto child = static_pointer_cast<tile>(rep->item_at(i));
            check(child && *child->index == i && *child->value == expected[i] &&
                      *child->x == 72 + 78 * i,
                  "Repeater model mutation broke index, data or sibling order");
        }
        check(*target->implicit_width == 136 + 78 * expected.size(),
              "Repeater callback left incorrect row geometry");
    }
    trackable<vector_model<bool>> bits{{true, false}};
    auto target = make_ptr<item>();
    auto rep = target->add<repeater<bool>>();
    rep->set_target(target);
    rep->set_model(bits);
    check(*rep->count == 0,
          "Repeater reported a nonzero count before delegate setup");
    check(!rep->item_at(0),
          "Repeater created an item before its delegate was configured");
    rep->set_delegate<item>(
        [](item& child, property<int>&, property<bool>& data) {
            child.width = BIND((data, value), value ? 20.f : 10.f);
        });
    check(*rep->count == bits->size() && rep->item_at(0),
          "Repeater did not populate the model after delegate setup");
    bits->set(0, false);
    bits->append(true);
    check(*rep->count == 3 && *rep->item_at(0)->width == 10 &&
              *rep->item_at(2)->width == 20,
          "Repeater failed to snapshot boolean model values");
}

void check_repeater_live_roles()
{
    struct tile : item
    {
        property<int> index{-1}, value{0}, doubled{0};
    };
    for (int mode = 0; mode < 4; ++mode)
    {
        trackable<vector_model<int>> model{{10, 20, 30}};
        auto target = make_ptr<item>();
        auto rep = target->add<repeater<int>>();
        rep->set_target(target);
        bool fired = false;
        int created = 0, value = -1, index = -1, binding = -1, count = -1,
            created_during = -1;
        rep->set_delegate<tile>([&](tile& child, property<int>& row_index,
                                    property<int>& data) {
            child.index = BIND_EQ(row_index);
            child.value = BIND_EQ(data);
            child.doubled = BIND((child.value, v), v * 2);
            ++created;
            const int trigger = mode == 1 ? 20 : mode == 3 ? 30 : 10;
            if (!fired && *data == trigger)
            {
                fired = true;
                if (mode < 2)
                {
                    model->set(0, 77);
                }
                else if (mode == 2)
                {
                    model->insert(0, 99);
                    model->set(1, 77);
                }
                else
                {
                    model->remove(0);
                    model->set(1, 77);
                }
                auto selected = mode == 1
                                    ? static_pointer_cast<tile>(rep->item_at(0))
                                    : item::tracking_from(&child);
                value = *selected->value;
                index = *selected->index;
                binding = *selected->doubled;
                count = *rep->count;
                created_during = created;
            }
        });
        rep->set_model(model);
        check(value == 77 && index == (mode >= 2 ? 1 : 0) && binding == 154 &&
                  count == model->size() &&
                  created_during == (mode == 0   ? 1
                                     : mode == 3 ? 3
                                                 : 2),
              "Repeater returned stale role, index, binding or count during "
              "setup");
        check(*rep->count == model->size() && created == (mode == 2 ? 4 : 3),
              "Repeater reentrant edits changed delegate creation counts");
        for (int i = 0; i < model->size(); ++i)
        {
            auto child = static_pointer_cast<tile>(rep->item_at(i));
            check(child && *child->index == i &&
                      *child->value == model->at(i) &&
                      *child->doubled == model->at(i) * 2,
                  "Repeater live edits left incorrect final role bindings");
        }
    }
}

void check_repeater_nested_notifications()
{
    struct tile : item
    {
        property<int> index{-1}, value{0}, doubled{0};
    };
    for (int mode = 0; mode < 4; ++mode)
    {
        trackable<vector_model<int>> model{{10, 20, 30}};
        auto target = make_ptr<item>();
        auto rep = target->add<repeater<int>>();
        rep->set_target(target);
        bool armed = false, fired = false;
        int created = 0, value = -1, index = -1, binding = -1, count = -1,
            born = -1, caller_index = -1;
        auto react = [&](tile& caller, bool from_binding) {
            if (!armed || fired || from_binding != (mode == 1) ||
                *caller.index != (mode == 3 ? 1 : 0) || *caller.value != 33)
            {
                return;
            }
            fired = true;
            int selected = 1;
            if (mode < 2)
            {
                model->set(1, 77);
            }
            else if (mode == 2)
            {
                model->insert(0, 99);
                model->set(3, 77);
                selected = 3;
            }
            else
            {
                model->remove(0);
                model->set(1, 77);
            }
            auto child = static_pointer_cast<tile>(rep->item_at(selected));
            value = child ? *child->value : -1;
            index = child ? *child->index : -1;
            binding = child ? *child->doubled : -1;
            count = *rep->count;
            born = created;
            caller_index = *caller.index;
        };
        rep->set_delegate<tile>(
            [&](tile& child, property<int>& row_index, property<int>& data) {
                child.index = BIND_EQ(row_index);
                child.value = BIND_EQ(data);
                child.doubled = BIND((child.value, v), v * 2);
                ++created;
                auto weak = object::tracking_from(&child);
                child.value.value_changed() += [&, weak](int) mutable {
                    if (weak)
                    {
                        react(*weak, false);
                    }
                };
                child.doubled.value_changed() += [&, weak](int) mutable {
                    if (weak)
                    {
                        react(*weak, true);
                    }
                };
            });
        rep->set_model(model);
        armed = true;
        model->set(mode == 3 ? 1 : 0, 33);
        check(value == 77 && binding == 154 && index == (mode == 2 ? 3 : 1) &&
                  count == model->size() && born == (mode == 2 ? 4 : 3) &&
                  caller_index == (mode == 2 ? 1 : 0),
              "Repeater returned stale values from a nested binding "
              "notification");
        check(*rep->count == model->size(),
              "nested notification changed the Repeater row count");
        for (int i = 0; i < model->size(); ++i)
        {
            auto child = static_pointer_cast<tile>(rep->item_at(i));
            check(child && *child->index == i &&
                      *child->value == model->at(i) &&
                      *child->doubled == model->at(i) * 2,
                  "nested notification left stale final role bindings");
        }
    }
    class range_model : public vector_model<int>
    {
    public:
        range_model() : vector_model<int>({10, 20, 30}) {}
        void update_all()
        {
            this->row(0) = 33;
            this->row(1) = 44;
            this->row(2) = 55;
            data_changed(0, 2);
        }
    };
    for (int mode = 0; mode < 3; ++mode)
    {
        trackable<range_model> model;
        auto target = make_ptr<item>();
        auto rep = target->add<repeater<int>>();
        rep->set_target(target);
        bool armed = false, fired = false, chained = false;
        int observed = -1, chain = -1;
        rep->set_delegate<tile>([&](tile& child, property<int>& row_index,
                                    property<int>& data) {
            child.index = BIND_EQ(row_index);
            child.value = BIND_EQ(data);
            child.doubled = BIND((child.value, v), v * 2);
            auto weak = object::tracking_from(&child);
            child.value.value_changed() += [&, weak](int value) mutable {
                if (!weak || !armed)
                {
                    return;
                }
                if (*weak->index == 0 && value == 33 && !fired)
                {
                    fired = true;
                    model->set(1, mode == 1 ? 20 : 77);
                    observed =
                        *static_pointer_cast<tile>(rep->item_at(1))->value;
                }
                if (mode == 2 && *weak->index == 1 && value == 77 && !chained)
                {
                    chained = true;
                    model->set(2, 88);
                    chain = *static_pointer_cast<tile>(rep->item_at(2))->value;
                }
            };
        });
        rep->set_model(model);
        armed = true;
        model->update_all();
        check(observed == (mode == 1 ? 20 : 77) &&
                  chain == (mode == 2 ? 88 : -1),
              "range notification did not expose a newer nested write");
        for (int i = 0; i < 3; ++i)
        {
            auto child = static_pointer_cast<tile>(rep->item_at(i));
            check(child && *child->value == model->at(i) &&
                      *child->doubled == model->at(i) * 2,
                  "older range overwrote a newer nested role assignment");
        }
    }
}

template <typename Pos>
void check_positioner_edges(int panel)
{
    auto p = make_ptr<Pos>();
    p->width = panel == 3 ? 200 : 340;
    p->height = 186;
    p->spacing = 6;
    p->padding = 8;
    p->left_padding = 22;
    p->top_padding = 5;
    if constexpr (std::is_same_v<Pos, grid>)
    {
        p->rows = 2;
        p->columns = 3;
    }
    std::vector<tracking_ptr<item>> children;
    const int widths[]{52, 0, 38, 44, 36, 58};
    const int heights[]{20, 18, 0, 24, 26, 16};
    for (int i = 0; i < 6; ++i)
    {
        auto child = p->template add<item>();
        child->width = widths[i];
        child->height = heights[i];
        child->x = 3 + 4 * i;
        child->y = 2 + i;
        child->visible = i != 3;
        children.push_back(child);
    }
    p->polish_tree();
    const int expected_widths[]{188, 88, 188, 188};
    const int expected_heights[]{39, 87, 45, 39};
    check(
        *p->implicit_width == expected_widths[panel] &&
            *p->implicit_height == expected_heights[panel],
        "positioner implicit size includes skipped children or cross offsets");
    children[1]->width = 32;
    children[2]->height = 22;
    children[3]->visible = true;
    p->polish_tree();
    const auto x = *children[4]->x;
    const auto y = *children[4]->y;
    children[0]->visible = false;
    children[4]->width = 0;
    p->polish_tree();
    check(*children[4]->x == x && *children[4]->y == y,
          "excluded positioner child moved through an obsolete anchor");
    p->padding = 14;
    p->polish_tree();
    check(*p->left_padding == 22 && *p->top_padding == 5 &&
              *p->right_padding == 14 && *p->bottom_padding == 14,
          "uniform padding overwrote an explicit positioner side");
    p->right_padding = 14;
    p->padding = 4;
    check(*p->right_padding == 14 && *p->bottom_padding == 4,
          "equal-value side assignment did not detach default padding");
}

bool shows_color(window& target, color expected)
{
    const auto pixels = target.snapshot().read_pixels();
    if (!pixels)
    {
        return false;
    }
    const auto x = static_cast<std::size_t>(probe_x * pixels.width /
                                            static_cast<float>(target.width));
    const auto y = static_cast<std::size_t>(probe_y * pixels.height /
                                            static_cast<float>(target.height));
    const auto* pixel = pixels.data.data() + y * pixels.row_bytes + x * 4;
    const auto channel = [&](int index) {
        return static_cast<int>(std::to_integer<std::uint8_t>(pixel[index]));
    };
    return channel(0) == expected.r && channel(1) == expected.g &&
           channel(2) == expected.b && channel(3) == expected.a;
}

void post_mouse(SDL_WindowID window, Uint32 type)
{
    SDL_Event value{};
    value.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        value.motion.windowID = window;
        value.motion.x = probe_x;
        value.motion.y = probe_y;
    }
    else
    {
        value.button.windowID = window;
        value.button.button = SDL_BUTTON_LEFT;
        value.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        value.button.x = probe_x;
        value.button.y = probe_y;
    }
    check(gfx::event_push(value), "cannot post a mouse event");
}

bool main_loop_uses_animation_frames()
{
    int mode{}, value{};
    emscripten_get_main_loop_timing(&mode, &value);
    return mode == EM_TIMING_RAF && value == 1;
}

// The browser has no system fonts, so these come from the built-in Roboto.
void check_font_styles()
{
    const auto width_of = [](font_weight weight, bool italic) {
        circle::text value;
        value.font.pixel_size = 40;
        value.font.weight = weight;
        value.font.italic = italic;
        value.text = "Wide label text";
        return *value.implicit_width;
    };
    const auto normal = width_of(font_weight::normal, false);
    check(normal > 0, "the default font is missing");
    check(width_of(font_weight::bold, false) != normal,
          "bold text uses the regular font");
    check(width_of(font_weight::normal, true) != normal,
          "italic text uses the regular font");
}

} // namespace

// Presses the right arrow on the element with the focus of the browser, or
// first gives it to the slider.
void press_mirrored_slider()
{
    EM_ASM({
        var slider = document.querySelector('[role="slider"]');
        if (!document.activeElement ||
            document.activeElement.getAttribute("role") != "slider")
        {
            if (Module.circleSliderStepped)
            {
                return;
            }
            slider.focus();
        }
        Module.circleSliderStepped = true;
        var event = new KeyboardEvent(
            "keydown", {key: "ArrowRight", bubbles: true, cancelable: true});
        document.activeElement.dispatchEvent(event);
    });
}

int main(int argc, char* argv[])
{
    check(argc == 2, "usage: circle-wasm-smoke-test opengl|raster");
    const std::string_view renderer = argv[1];
    setenv("CIRCLE_RENDERER", argv[1], 1);

    application app;
    check_font_styles();
    check_loader_geometry();
    check_loader_callback_lifetime();
    check_component_factory_lifetime();
    check_owning_pointer_replacement();
    check_repeater_model_callbacks();
    check_repeater_live_roles();
    check_repeater_nested_notifications();
    check_positioner_edges<row>(0);
    check_positioner_edges<column>(1);
    check_positioner_edges<grid>(2);
    check_positioner_edges<flow>(3);
    SDL_Event touch{};
    touch.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.x = 100.f / 319.f;
    touch.tfinger.y = 80.f / 239.f;
    auto position = to_circle_event(touch, {320, 240}).pointer.position;
    check(std::abs(position.x - 100.f) < .0001f &&
              std::abs(position.y - 80.f) < .0001f,
          "browser touch normalization changed logical coordinates");
    touch.tfinger.x = touch.tfinger.y = 1;
    position = to_circle_event(touch, {320, 240}).pointer.position;
    check(position == point{319, 239}, "touch endpoint is outside the canvas");
    position = to_circle_event(touch, {1, 1}).pointer.position;
    check(position == point{}, "single-pixel touch extent is not at zero");

    window main_window{320, 240};
    const auto backend = main_window.renderer_name();
    std::printf("renderer: %s\n", backend.c_str());
    check(backend.find(renderer == "opengl" ? "Ganesh" : "raster") !=
              std::string::npos,
          "the requested renderer is not in use");
    // The test browser renders through SwiftShader (see CMakeLists.txt).
    check(!main_window.hardware_accelerated(),
          "a software renderer was reported as hardware accelerated");

    auto surface = main_window.content_item()->add<rectangle>();
    surface->anchors.fill(surface->parent());
    surface->color = idle_color;
    auto area = surface->add<mouse_area>();
    area->anchors.fill(area->parent());
    int clicks{};
    area->clicked.connect([&] {
        ++clicks;
        surface->color = clicked_color;
    });

    auto accessible_button = main_window.content_item()->add<button>();
    accessible_button->text = "Smoke";
    accessible_button->x = 240;
    accessible_button->y = 190;
    accessible_button->width = 70;
    accessible_button->height = 40;
    int accessible_clicks{};
    accessible_button->clicked.connect([&] { ++accessible_clicks; });

    auto accessible_slider = main_window.content_item()->add<slider>();
    accessible_slider->y = 200;
    accessible_slider->width = 100;
    accessible_slider->to = 10;
    accessible_slider->value = 4;
    accessible_slider->step_size = 1;

    trackable<vector_tree_model<std::string>> files{1};
    files->append(files->append(root_node, {"folder"}), {"inside"});
    files->append(root_node, {"file"});
    auto accessible_tree =
        main_window.content_item()->add<tree_view<std::string>>();
    accessible_tree->y = 120;
    accessible_tree->width = 100;
    accessible_tree->height = 70;
    accessible_tree->set_model(files);

    auto accessible_choice = main_window.content_item()->add<combo_box>();
    accessible_choice->x = 120;
    accessible_choice->model = std::vector<std::string>{"one", "two", "three"};

    int step{};
    timer driver;
    driver.interval = 250;
    driver.repeat = true;
    driver.triggered.connect([&] {
        switch (step++)
        {
        case 0:
        {
            check(main_loop_uses_animation_frames(),
                  "main loop is not paced by requestAnimationFrame");
            check(shows_color(main_window, idle_color),
                  "initial frame has an unexpected color");
            const auto id = gfx::window_ids().front();
            post_mouse(id, SDL_EVENT_MOUSE_MOTION);
            post_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN);
            post_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP);
            break;
        }
        case 1:
        {
            check(clicks == 1, "the click was not delivered");
            check(shows_color(main_window, clicked_color),
                  "frame after the click has an unexpected color");
            check(main_loop_uses_animation_frames(),
                  "main loop left requestAnimationFrame after rendering");
            const int mirrored = EM_ASM_INT({
                var element = document.querySelector(
                    '[role="button"][aria-label="Smoke"]');
                if (!element)
                {
                    return 0;
                }
                element.click();
                return 1;
            });
            check(mirrored == 1, "the ARIA mirror lacks the button");
            const int described = EM_ASM_INT({
                var get = function(selector, attribute)
                {
                    var element = document.querySelector(selector);
                    return element ? element.getAttribute(attribute) : null;
                };
                var row = '[role="treegrid"] > [role="row"]';
                return get('[role="slider"]', "aria-valuemin") == "0" &&
                       get('[role="slider"]', "aria-valuemax") == "10" &&
                       get('[role="slider"]', "aria-valuenow") == "4" &&
                       get('[role="treegrid"]', "aria-rowcount") == "2" &&
                       get(row, "aria-level") == "1" &&
                       get(row, "aria-rowindex") == "1" &&
                       get(row, "aria-expanded") == "false" &&
                       get(row + ' > [role="gridcell"]', "aria-selected") ==
                           "false";
            });
            check(described == 1,
                  "the ARIA mirror lacks ranges, rows or negative states");
            press_mirrored_slider();
            break;
        }
        case 2:
        {
            check(*accessible_slider->value == 5,
                  "the ARIA mirror did not step the slider once");
            // The element was rebuilt and has to keep the focus.
            press_mirrored_slider();
            EM_ASM({
                document.querySelector('[role="treegrid"] [role="gridcell"]')
                    .click();
            });
            break;
        }
        case 3:
            check(*accessible_slider->value == 6,
                  "the mirrored slider lost the focus after a step");
            check(*accessible_tree->current_row == 0,
                  "the ARIA mirror did not press the tree cell");
            accessible_tree->expand(0);
            break;
        case 4:
            check(EM_ASM_INT({
                      return document.querySelectorAll(
                                         '[role="row"][aria-level="2"]')
                                     .length == 1 &&
                             document.querySelector(
                                 '[role="row"][aria-expanded="true"]') &&
                             document
                                     .getElementById(Module.canvas.getAttribute(
                                         "aria-activedescendant"))
                                     .getAttribute("role") == "gridcell";
                  }) == 1,
                  "the ARIA mirror does not show the expanded row");
            accessible_choice->popup_open = true;
            break;
        case 5:
            check(EM_ASM_INT({
                      var rows = document.querySelectorAll(
                          '[role="listbox"] > [role="option"]');
                      if (rows.length != 3 ||
                          rows[1].getAttribute("aria-label") != "two" ||
                          rows[1].getAttribute("aria-selected") != "false" ||
                          rows[1].getAttribute("aria-posinset") != "2" ||
                          rows[1].getAttribute("aria-setsize") != "3")
                      {
                          return 0;
                      }
                      rows[1].click();
                      return 1;
                  }) == 1,
                  "the ARIA mirror lacks the rows of the open combo box");
            check(*accessible_choice->current_index == 1,
                  "the ARIA mirror did not choose a row");
            check(accessible_clicks == 1,
                  "the ARIA mirror did not activate the button");
            std::printf("PASS\n");
            std::fflush(stdout);
            app.quit();
            break;
        default:
            break;
        }
    });
    driver.start();

    main_window.show();
    return app.exec();
}
