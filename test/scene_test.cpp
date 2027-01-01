#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/popup.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/render_target.hpp>
#include <circle/row.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/shortcut.hpp>
#include <circle/tap_handler.hpp>
#include <circle/text_input.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace circle;

namespace {

struct rgba
{
    std::uint8_t r, g, b, a;
    bool operator==(const rgba& other) const
    {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
};

rgba pixel_at(const void* pixels, std::size_t row_bytes, int x, int y)
{
    const auto* p = static_cast<const std::uint8_t*>(pixels) + y * row_bytes +
                    static_cast<std::size_t>(x) * 4;
    return {p[0], p[1], p[2], p[3]};
}

rgba pixel_at(const raster_target& target, int x, int y)
{
    return pixel_at(target.pixels(), target.row_bytes(), x, y);
}

rgba opaque(color value)
{
    return {value.r, value.g, value.b, 0xff};
}

class unavailable_target : public render_target
{
public:
    int attempts{};

protected:
    bool begin_frame(gfx::context&) override
    {
        ++attempts;
        return false;
    }
    void end_frame(gfx::context&) override {}
};

class balanced_target : public render_target
{
public:
    int begun{};
    int ended{};
    int aborted{};
    bool active{};

protected:
    bool begin_frame(gfx::context& ctx) override
    {
        ++begun;
        active = true;
        ctx.surface = surface_.get();
        ctx.canvas = surface_->getCanvas();
        return true;
    }

    void end_frame(gfx::context&) override
    {
        if (!active)
        {
            throw std::logic_error("frame is not active");
        }
        active = false;
        ++ended;
    }

    void abort_frame(gfx::context&) noexcept override
    {
        active = false;
        ++aborted;
    }

private:
    sk_sp<SkSurface> surface_{
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(10, 10))};
};

class draw_hook : public item
{
public:
    std::function<void()> on_draw;
    std::function<void()> on_polish;

    void request_polish() { set_polish_needed(); }

protected:
    void draw(gfx::context) override
    {
        if (on_draw)
        {
            on_draw();
        }
    }
    void polish() override
    {
        if (on_polish)
        {
            on_polish();
        }
    }
};

event button_event(pointer_event_type type, float x, float y)
{
    event result;
    result.type = event_type::pointer;
    result.pointer.type = type;
    result.pointer.position = {x, y};
    result.pointer.button = mouse_button::left;
    result.pointer.buttons = type == pointer_event_type::press
                                 ? mouse_buttons::left
                                 : mouse_buttons::none;
    return result;
}

event motion_event(float x, float y)
{
    event result;
    result.type = event_type::pointer;
    result.pointer.type = pointer_event_type::move;
    result.pointer.position = {x, y};
    return result;
}

} // namespace

TEST_CASE("Scene renders into owned raster targets without a window", "[scene]")
{
    runtime host_runtime;
    scene view{40, 20};
    auto red = view.content_item()->add<rectangle>();
    red->x = 20;
    red->width = 10;
    red->height = 20;
    red->color = color{0xff, 0, 0};
    REQUIRE(view.as_window() == nullptr);
    REQUIRE(red->scene() == &view);
    REQUIRE(red->window() == nullptr);

    raster_target standard{40, 20};
    REQUIRE(view.render(standard) == render_result::rendered);
    REQUIRE(standard.pixel_width() == 40);
    REQUIRE(pixel_at(standard, 25, 10) == rgba{0xff, 0, 0, 0xff});
    REQUIRE(pixel_at(standard, 5, 10) == opaque(view.theme->window_background));

    raster_target dense{40, 20, 2.0f};
    REQUIRE(view.render(dense) == render_result::rendered);
    REQUIRE(dense.pixel_width() == 80);
    REQUIRE(dense.pixel_height() == 40);
    REQUIRE(pixel_at(dense, 41, 20) == rgba{0xff, 0, 0, 0xff});
    REQUIRE(pixel_at(dense, 38, 20) == opaque(view.theme->window_background));

    raster_target transparent{40, 20};
    REQUIRE(view.render(transparent, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(pixel_at(transparent, 5, 10).a == 0);

    const auto copy = transparent.read_pixels();
    REQUIRE(copy);
    REQUIRE(copy.row_bytes == 160);
    REQUIRE(pixel_at(copy.data.data(), copy.row_bytes, 25, 10) ==
            rgba{0xff, 0, 0, 0xff});
    const auto snapshot = transparent.texture();
    REQUIRE(snapshot.width() == 40);
    REQUIRE_FALSE(snapshot.gpu_backed());
    REQUIRE(snapshot.bounds.width == 40.0f);

    raster_target fractional{1, 1, 1.5f};
    REQUIRE(fractional.pixel_width() == 2);
    REQUIRE(fractional.pixel_height() == 2);
    REQUIRE(fractional.texture().bounds.width == 1.0f);
    REQUIRE(fractional.texture().bounds.height == 1.0f);

    transparent.resize(10, 10, 3.0f);
    REQUIRE(transparent.pixel_width() == 30);
}

TEST_CASE("A gradient paints once it has stops", "[scene]")
{
    runtime host_runtime;
    scene view{80, 60};
    auto tile = view.content_item()->add<rectangle>();
    tile->anchors.fill(view.content_item());
    tile->color = red;
    gradient fill;
    fill.set_orientation(orientation::horizontal);
    tile->gradient = fill;
    raster_target target{80, 60};
    REQUIRE(view.render(target) == render_result::rendered);
    CHECK(pixel_at(target, 40, 30).r == 255);
    CHECK(pixel_at(target, 40, 30).g == 0);

    gradient downwards;
    downwards.add({0, black});
    downwards.add({1, white});
    tile->gradient = downwards;
    REQUIRE(view.render(target) == render_result::rendered);
    CHECK(pixel_at(target, 5, 5).r < 50);
    CHECK(pixel_at(target, 5, 55).r > 200);
    CHECK(pixel_at(target, 75, 5).r == pixel_at(target, 5, 5).r);
}

TEST_CASE("Rectangle border preserves interior gradient colors", "[scene]")
{
    const auto direction =
        GENERATE(orientation::horizontal, orientation::vertical);
    runtime host_runtime;
    scene view{80, 60};
    auto tile = view.content_item()->add<rectangle>();
    tile->anchors.fill(view.content_item());
    tile->gradient = gradient{direction, {{0, black}, {1, white}}};
    tile->border_color = red;

    raster_target target{80, 60};
    REQUIRE(view.render(target) == render_result::rendered);
    const auto near_start = pixel_at(target, 12, 12);
    const auto near_end = pixel_at(target, 67, 47);
    REQUIRE(near_start.r < near_end.r);

    tile->border_width = 10;
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 4, 30) == opaque(red));
    REQUIRE(pixel_at(target, 12, 12) == near_start);
    REQUIRE(pixel_at(target, 67, 47) == near_end);
}

TEST_CASE("Children bounds include offsets and hidden items", "[scene]")
{
    trackable<item> parent;
    property<rect> bounds = BIND_EQ(parent->children_rect);
    REQUIRE(*bounds == rect{});
    auto child = parent->add<item>();
    child->x = -20;
    child->y = 5;
    child->width = 100;
    child->height = 30;
    REQUIRE(*bounds == rect{-20, 5, 100, 30});
    REQUIRE(parent->children_width == 80);
    child->visible = false;
    REQUIRE(parent->children_width == 0);
    REQUIRE(*bounds == rect{-20, 5, 100, 30});
    auto other = make_ptr<item>();
    parent->add(other);
    other->x = 90;
    REQUIRE(*bounds == rect{-20, 0, 110, 35});
    other.reset();
    REQUIRE(*bounds == rect{-20, 5, 100, 30});
}

TEST_CASE("Negative z children render below their parent's content", "[scene]")
{
    runtime host_runtime;
    scene view{20, 20};
    auto parent = view.content_item()->add<rectangle>();
    parent->width = 20;
    parent->height = 20;
    parent->color = color{0xff, 0, 0};
    auto child = parent->add<rectangle>();
    child->width = 20;
    child->height = 20;
    child->color = color{0, 0, 0xff};
    child->z = -0.5f;

    raster_target target{20, 20};
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 10, 10) == rgba{0xff, 0, 0, 0xff});

    child->z = 0;
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 10, 10) == rgba{0, 0, 0xff, 0xff});
}

TEST_CASE("Scene snapshot uses the frame path, DPR and background options",
          "[scene]")
{
    runtime host_runtime;
    scene view{10, 6};
    auto red = view.content_item()->add<rectangle>();
    red->x = 5;
    red->width = 5;
    red->height = 6;
    red->color = color{0xff, 0, 0};

    const auto snapshot = view.snapshot(2.0f, {render_background::transparent});
    REQUIRE(snapshot);
    REQUIRE(snapshot.width() == 20);
    REQUIRE(snapshot.height() == 12);
    REQUIRE(snapshot.bounds.width == 10.0f);
    REQUIRE_FALSE(snapshot.gpu_backed());

    const auto pixels = snapshot.read_pixels();
    REQUIRE(pixels);
    REQUIRE(pixel_at(pixels.data.data(), pixels.row_bytes, 2, 2).a == 0);
    REQUIRE(pixel_at(pixels.data.data(), pixels.row_bytes, 12, 2) ==
            rgba{0xff, 0, 0, 0xff});
}

TEST_CASE("Scene snapshot preserves pending presentation state", "[scene]")
{
    runtime host_runtime;
    scene view{10, 6};
    raster_target presentation{10, 6};
    int presented_frames{};
    view.frame_rendered.connect([&] { ++presented_frames; });

    REQUIRE(view.update_pending());
    REQUIRE(view.snapshot());
    REQUIRE(view.update_pending());
    REQUIRE(presented_frames == 0);
    REQUIRE(view.render_if_needed(presentation) == render_result::rendered);
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(presented_frames == 1);

    REQUIRE(view.snapshot());
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(presented_frames == 1);
}

TEST_CASE("Raster targets borrow caller memory and validate descriptors",
          "[scene]")
{
    runtime host_runtime;
    constexpr std::uint32_t width = 6;
    constexpr std::uint32_t height = 4;
    constexpr std::size_t row_bytes = (width + 2) * 4;
    constexpr std::uint32_t sentinel = 0xdeadbeef;
    std::vector<std::uint32_t> memory(row_bytes / 4 * height, sentinel);

    scene view{width, height};
    auto fill = view.content_item()->add<rectangle>();
    fill->width = width;
    fill->height = height;
    fill->color = color{0, 0, 0xff};
    {
        raster_target target{memory.data(), width, height, row_bytes};
        REQUIRE(target.row_bytes() == row_bytes);
        REQUIRE(view.render(target) == render_result::rendered);
        REQUIRE_THROWS_AS(target.resize(2, 2), std::logic_error);
    }
    for (std::uint32_t y = 0; y < height; ++y)
    {
        REQUIRE(pixel_at(memory.data(), row_bytes, 0, y) ==
                rgba{0, 0, 0xff, 0xff});
        REQUIRE(pixel_at(memory.data(), row_bytes, width - 1, y) ==
                rgba{0, 0, 0xff, 0xff});
        REQUIRE(memory[y * row_bytes / 4 + width] == sentinel);
        REQUIRE(memory[y * row_bytes / 4 + width + 1] == sentinel);
    }

    REQUIRE_THROWS_AS((raster_target{nullptr, width, height, row_bytes}),
                      std::invalid_argument);
    REQUIRE_THROWS_AS((raster_target{memory.data(), width, height, 8}),
                      std::invalid_argument);
    REQUIRE_THROWS_AS((raster_target{memory.data(), 0, height, row_bytes}),
                      std::invalid_argument);
    REQUIRE_THROWS_AS((raster_target{10, 10, 0.0f}), std::invalid_argument);
    REQUIRE_THROWS_AS(
        (raster_target{10, 10, std::numeric_limits<float>::quiet_NaN()}),
        std::invalid_argument);
    REQUIRE_THROWS_AS((raster_target{0, 10}), std::invalid_argument);
    REQUIRE_THROWS_AS((raster_target{100000, 100000}), std::invalid_argument);
}

TEST_CASE("Scene coalesces update requests and keeps changes made mid-frame",
          "[scene]")
{
    runtime host_runtime;
    scene view{20, 20};
    raster_target target{20, 20};
    int requests = 0;
    int frames = 0;
    view.update_requested.connect([&] { ++requests; });
    view.frame_rendered.connect([&] { ++frames; });

    REQUIRE(view.update_pending());
    REQUIRE(view.render_if_needed(target) == render_result::rendered);
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(view.render_if_needed(target) == render_result::up_to_date);
    REQUIRE(frames == 1);

    auto box = view.content_item()->add<rectangle>();
    box->width = 5;
    box->color = color{0, 0xff, 0};
    REQUIRE(view.update_pending());
    REQUIRE(requests == 1);

    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(frames == 3);

    // Polish-time changes are painted in the same frame.
    auto hook = view.content_item()->add<draw_hook>();
    hook->on_polish = [&] { box->height = 20; };
    hook->request_polish();
    REQUIRE(requests == 2);
    REQUIRE(view.render_if_needed(target) == render_result::rendered);
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(pixel_at(target, 2, 10) == rgba{0, 0xff, 0, 0xff});

    // Paint-time changes stay pending for the next frame.
    hook->on_draw = [&] { box->x = 10; };
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.update_pending());
    REQUIRE(requests == 3);
    hook->on_draw = nullptr;
    REQUIRE(view.render_if_needed(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 12, 10) == rgba{0, 0xff, 0, 0xff});
    REQUIRE_FALSE(view.update_pending());
}

TEST_CASE("Polish work is isolated per scene and drains unattached trees",
          "[scene]")
{
    runtime host_runtime;
    scene first{20, 20};
    scene second{20, 20};
    raster_target target{20, 20};

    auto first_hook = first.content_item()->add<draw_hook>();
    auto second_hook = second.content_item()->add<draw_hook>();
    int second_polishes = 0;
    second_hook->on_polish = [&] { ++second_polishes; };
    second_hook->request_polish();

    REQUIRE(first.render(target) == render_result::rendered);
    REQUIRE(second_polishes == 0);
    REQUIRE(second.render(target) == render_result::rendered);
    REQUIRE(second_polishes == 1);

    auto unattached = make_ptr<item>();
    auto earlier = unattached->add<draw_hook>();
    auto later = unattached->add<draw_hook>();
    int earlier_polishes = 0;
    earlier->on_polish = [&] { ++earlier_polishes; };
    later->on_polish = [&] { earlier->request_polish(); };
    later->request_polish();
    unattached->polish_tree();
    REQUIRE(earlier_polishes == 1);
}

TEST_CASE("Unavailable targets and reentrant renders keep the scene pending",
          "[scene]")
{
    runtime host_runtime;
    scene view{10, 10};
    raster_target target{10, 10};
    REQUIRE(view.render(target) == render_result::rendered);

    int requests = 0;
    view.update_requested.connect([&] { ++requests; });
    unavailable_target unavailable;

    // A forced render of a clean scene must create a new pending transition.
    REQUIRE(view.render(unavailable) == render_result::target_unavailable);
    REQUIRE(unavailable.attempts == 1);
    REQUIRE(view.update_pending());
    REQUIRE(requests == 1);
    REQUIRE(view.render(target) == render_result::rendered);

    auto box = view.content_item()->add<rectangle>();
    box->width = 4;
    REQUIRE(requests == 2);
    REQUIRE(view.render_if_needed(unavailable) ==
            render_result::target_unavailable);
    REQUIRE(unavailable.attempts == 2);
    REQUIRE(view.update_pending());
    REQUIRE(requests == 2);

    auto hook = view.content_item()->add<draw_hook>();
    render_result nested{};
    hook->on_draw = [&] { nested = view.render(target); };
    REQUIRE(view.render_if_needed(target) == render_result::rendered);
    REQUIRE(nested == render_result::busy);

    hook->on_draw = nullptr;
    render_result nested_from_signal{};
    bool attempt_nested_from_signal = true;
    view.frame_rendered.connect([&] {
        if (attempt_nested_from_signal)
        {
            attempt_nested_from_signal = false;
            nested_from_signal = view.render(target);
        }
    });
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(nested_from_signal == render_result::busy);

    balanced_target balanced;
    hook->on_draw = [] { throw std::runtime_error("paint failed"); };
    const int requests_before_failure = requests;
    REQUIRE_THROWS_AS(view.render(balanced), std::runtime_error);
    REQUIRE_FALSE(balanced.active);
    REQUIRE(balanced.begun == 1);
    REQUIRE(balanced.ended == 0);
    REQUIRE(balanced.aborted == 1);
    REQUIRE(view.update_pending());
    REQUIRE(requests == requests_before_failure + 1);

    hook->on_draw = nullptr;
    REQUIRE(view.render(balanced) == render_result::rendered);
    REQUIRE_FALSE(balanced.active);
    REQUIRE(balanced.ended == 1);
    REQUIRE(balanced.aborted == 1);
}

TEST_CASE("Scenes own independent themes, overlays and focus", "[scene]")
{
    application app;
    scene first{200, 100};
    scene second{200, 100};
    auto custom = light_theme();
    custom.control_height = 50;
    first.theme = custom;

    auto control = make_ptr<button>();
    first.content_item()->add(control);
    REQUIRE(*control->implicit_height == 50.0f);
    second.content_item()->add(control);
    REQUIRE(*control->implicit_height == light_theme().control_height);
    REQUIRE(control->scene() == &second);

    auto menu = make_ptr<popup>();
    menu->width = 150;
    menu->height = 60;
    menu->margins = 0;
    menu->focus = true;
    menu->set_parent(first.content_item());
    menu->open_at(120, 80);
    REQUIRE(menu->parent() == first.content_item());
    REQUIRE(*menu->x == 50.0f);
    REQUIRE(*menu->y == 40.0f);
    REQUIRE(detail::popup_of(first.active_focus_item().get()) == menu.get());
    REQUIRE_FALSE(second.active_focus_item());
    menu->close();
    REQUIRE_FALSE(first.active_focus_item());

    raster_target target{200, 100};
    first.theme = dark_theme();
    REQUIRE(first.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 1, 1) == opaque(dark_theme().window_background));
}

TEST_CASE("Moving a subtree clears input state from its old scene", "[scene]")
{
    application app;
    scene first{100, 100};
    scene second{100, 100};
    auto control = make_ptr<button>();
    control->width = 40;
    control->height = 40;
    first.content_item()->add(control);

    auto tap = make_ptr<tap_handler>(*control);
    int canceled_grabs = 0;
    tap->canceled.connect([&](const handler_point&) { ++canceled_grabs; });

    first.send_event(motion_event(20, 20));
    first.send_event(button_event(pointer_event_type::press, 20, 20));
    REQUIRE(*control->hovered);
    REQUIRE(*control->pressed);
    REQUIRE(*control->focus);
    REQUIRE(*tap->pressed);
    REQUIRE(first.active_focus_item() == control.get());

    second.content_item()->add(control);

    REQUIRE(control->scene() == &second);
    REQUIRE_FALSE(first.active_focus_item());
    REQUIRE(*control->focus);
    REQUIRE(second.active_focus_item() == control.get());
    REQUIRE(*control->active_focus);
    REQUIRE_FALSE(*control->hovered);
    REQUIRE_FALSE(*control->pressed);
    REQUIRE_FALSE(*tap->pressed);
    REQUIRE(canceled_grabs == 1);
}

TEST_CASE("Shortcuts may outlive their scene and runtime", "[scene]")
{
    ptr<shortcut> save;
    {
        application app;
        scene view{100, 100};
        save = make_ptr<shortcut>(view);
        save->sequence = "Ctrl+S";
    }
    save->sequence = "Ctrl+Shift+S";
    REQUIRE_NOTHROW(save.reset());
}

TEST_CASE("Ambiguous shortcuts notify one candidate per press in turn",
          "[scene]")
{
    application app;
    scene view{100, 100};
    shortcut older{view};
    shortcut newer{view};
    shortcut unique{view};
    older.sequence = "Ctrl+K";
    newer.sequence = "Ctrl+K";
    unique.sequence = "Ctrl+U";
    std::string order;
    older.activated_ambiguously.connect([&] { order += "o"; });
    newer.activated_ambiguously.connect([&] { order += "n"; });
    unique.activated.connect([&] { order += "u"; });
    const auto press = [&](char letter) {
        key_event key{static_cast<key_code>(letter)};
        key.modifiers = key_modifiers::left_control;
        view.send_key_event(key);
        REQUIRE(key.accepted);
    };

    press('k');
    press('k');
    press('k');
    press('u');
    press('k');
    REQUIRE(order == "nonun");
}

TEST_CASE("Shortcut sequences can name the plus key like QKeySequence",
          "[scene]")
{
    application app;
    scene view{100, 100};
    shortcut zoom_in{view};
    shortcut plus{view};
    zoom_in.sequence = "Ctrl++";
    plus.sequence = "+";
    int zooms = 0;
    int pluses = 0;
    zoom_in.activated.connect([&] { ++zooms; });
    plus.activated.connect([&] { ++pluses; });

    key_event key{key_code{'+'}};
    key.modifiers = key_modifiers::left_control;
    view.send_key_event(key);
    REQUIRE(zooms == 1);
    key = key_event{key_code{'+'}};
    view.send_key_event(key);
    REQUIRE(pluses == 1);
    REQUIRE(zooms == 1);
}

TEST_CASE("Shortcut text is normalized like QKeySequence portable text",
          "[scene]")
{
    application app;
    scene view{100, 100};
    shortcut value{view};
    const auto text_of = [&](const char* sequence) {
        value.sequence = sequence;
        REQUIRE(*value.native_text == *value.portable_text);
        return *value.portable_text;
    };
    REQUIRE(text_of("ctrl+s") == "Ctrl+S");
    REQUIRE(text_of(" Ctrl + S ") == "Ctrl+S");
    REQUIRE(text_of("shift+ctrl+alt+meta+a") == "Meta+Ctrl+Alt+Shift+A");
    REQUIRE(text_of("ctrl+return") == "Ctrl+Return");
    REQUIRE(text_of("ctrl+escape") == "Ctrl+Esc");
    REQUIRE(text_of("ctrl+pgup") == "Ctrl+PgUp");
    REQUIRE(text_of("Ctrl++") == "Ctrl++");
    REQUIRE(text_of("Ctrl+").empty());
    REQUIRE(text_of("A+B").empty());
    REQUIRE(text_of("").empty());
}

TEST_CASE("z changes stacking order but not the order of children", "[scene]")
{
    application app;
    scene view{100, 100};
    auto first = view.content_item()->add<mouse_area>();
    auto second = view.content_item()->add<mouse_area>();
    for (auto* area : {first.get(), second.get()})
    {
        area->width = area->height = 50;
    }
    std::string hits;
    first->clicked.connect([&] { hits += "1"; });
    second->clicked.connect([&] { hits += "2"; });
    const auto click = [&] {
        view.send_event(button_event(pointer_event_type::press, 20, 20));
        view.send_event(button_event(pointer_event_type::release, 20, 20));
    };

    click();
    first->z = 0.5f;
    click();
    first->z = 0;
    click();
    REQUIRE(hits == "212");
    REQUIRE(view.content_item()->children().front() == first.get());

    auto positioned = view.content_item()->add<row>();
    auto left = positioned->add<item>();
    auto middle = positioned->add<item>();
    auto right = positioned->add<item>();
    for (auto* cell : {left.get(), middle.get(), right.get()})
    {
        cell->width = cell->height = 10;
    }
    middle->z = 5;
    positioned->force_layout();
    REQUIRE(*left->x == 0);
    REQUIRE(*middle->x == 10);
    REQUIRE(*right->x == 20);
}

TEST_CASE("MouseArea tracks the pointer only while pressed without hover",
          "[scene]")
{
    application app;
    scene view{200, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->x = 10;
    area->y = 10;
    area->width = 30;
    area->height = 30;
    std::string log;
    area->entered.connect([&] { log += "E"; });
    area->exited.connect([&] { log += "X"; });
    area->clicked.connect([&](mouse_event&) { log += "C"; });

    view.send_event(motion_event(20, 20));
    view.send_event(motion_event(150, 20));
    REQUIRE(log.empty());

    view.send_event(button_event(pointer_event_type::press, 20, 20));
    view.send_event(motion_event(150, 20));
    view.send_event(motion_event(20, 20));
    view.send_event(button_event(pointer_event_type::release, 20, 20));
    REQUIRE(log == "EXECX");
    REQUIRE_FALSE(*area->contains_mouse);

    log.clear();
    area->hover_enabled = true;
    view.send_event(motion_event(20, 20));
    REQUIRE(log == "E");
    area->hover_enabled = false;
    REQUIRE(log == "EX");
}

TEST_CASE("MouseArea emits released while still pressed like Qt", "[scene]")
{
    application app;
    scene view{200, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 50;
    std::string log;
    area->pressed.value_changed().connect(
        [&](bool value) { log += value ? "P" : "p"; });
    area->released.connect([&](mouse_event&) { log += "R"; });
    area->clicked.connect([&](mouse_event&) { log += "C"; });
    view.send_event(button_event(pointer_event_type::press, 20, 20));
    view.send_event(button_event(pointer_event_type::release, 20, 20));
    REQUIRE(log == "PRpC");
}

TEST_CASE("Focused text editors override colliding shortcuts like Qt",
          "[scene]")
{
    application app;
    scene view{200, 100};
    auto field = view.content_item()->add<text_input>();
    auto other = view.content_item()->add<item>();
    std::string log;
    shortcut select_all{view};
    select_all.sequence = "Ctrl+A";
    select_all.activated.connect([&] { log += "A"; });
    shortcut letter{view};
    letter.sequence = "K";
    letter.activated.connect([&] { log += "K"; });
    shortcut save{view};
    save.sequence = "Ctrl+S";
    save.activated.connect([&] { log += "S"; });
    const auto press = [&](key_code code, key_modifiers modifiers) {
        key_event ev{code};
        ev.modifiers = modifiers;
        view.send_key_event(ev);
    };

    field->text = "hello";
    field->force_active_focus();
    press(key_code::a, key_modifiers::left_control);
    press(key_code::k, key_modifiers::none);
    press(key_code::s, key_modifiers::left_control);
    REQUIRE(log == "S");
    REQUIRE(*field->selected_text == "hello");

    log.clear();
    other->force_active_focus();
    press(key_code::a, key_modifiers::left_control);
    press(key_code::k, key_modifiers::none);
    REQUIRE(log == "AK");

    log.clear();
    field->read_only = true;
    field->force_active_focus();
    press(key_code::a, key_modifiers::left_control);
    press(key_code::k, key_modifiers::none);
    REQUIRE(log == "AK");
}

TEST_CASE("Scenes route injected pointer and key events", "[scene]")
{
    application app;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->x = 10;
    area->y = 10;
    area->width = 30;
    area->height = 30;
    area->hover_enabled = true;
    int clicks = 0;
    area->clicked.connect([&] { ++clicks; });

    view.send_event(motion_event(20, 20));
    REQUIRE(*area->contains_mouse);
    view.send_event(button_event(pointer_event_type::press, 20, 20));
    REQUIRE(*area->pressed);
    view.send_event(button_event(pointer_event_type::release, 20, 20));
    REQUIRE(clicks == 1);
    view.send_event(motion_event(80, 80));
    REQUIRE_FALSE(*area->contains_mouse);
    view.send_event(button_event(pointer_event_type::press, 80, 80));
    view.send_event(button_event(pointer_event_type::release, 80, 80));
    REQUIRE(clicks == 1);

    auto receiver = view.content_item()->add<item>();
    int keys = 0;
    receiver->key_pressed.connect([&](key_event& ev) {
        keys += ev.key == key_code::a;
        ev.accepted = true;
    });
    receiver->focus = true;
    REQUIRE(view.active_focus_item() == receiver.get());

    key_event key{key_code::a};
    view.send_key_event(key);
    REQUIRE(keys == 1);

    shortcut save{view};
    save.sequence = "Ctrl+S";
    int saves = 0;
    save.activated.connect([&] { ++saves; });
    key.key = static_cast<key_code>('s');
    key.modifiers = key_modifiers::left_control;
    key.accepted = false;
    view.send_key_event(key);
    REQUIRE(saves == 1);
    REQUIRE(keys == 1);

    shortcut close{view};
    close.sequence = "Shift+esc";
    int closes = 0;
    close.activated.connect([&] { ++closes; });
    key.key = key_code::escape;
    key.modifiers = key_modifiers::left_shift;
    key.accepted = false;
    view.send_key_event(key);
    REQUIRE(closes == 1);

    shortcut help{view};
    help.sequence = "F12";
    int helps = 0;
    help.activated.connect([&] { ++helps; });
    key.key = key_code::f12;
    key.modifiers = key_modifiers::none;
    key.accepted = false;
    view.send_key_event(key);
    REQUIRE(helps == 1);
}

TEST_CASE("A key handler may destroy the focused item after accepting the key",
          "[scene]")
{
    application app;
    scene view{100, 100};
    int parent_keys = 0;
    view.content_item()->key_pressed.connect(
        [&](key_event&) { ++parent_keys; });
    auto owned = make_ptr<item>();
    view.content_item()->add(tracking_ptr<item>{owned});
    owned->key_pressed.connect([&](key_event& ev) {
        ev.accepted = true;
        owned = nullptr;
    });
    owned->focus = true;
    REQUIRE(view.active_focus_item() == owned.get());

    key_event key{key_code::backspace};
    view.send_key_event(key);
    REQUIRE_FALSE(owned);
    REQUIRE(key.accepted);
    REQUIRE(parent_keys == 0);

    auto released = make_ptr<item>();
    view.content_item()->add(tracking_ptr<item>{released});
    released->key_released.connect([&](key_event& ev) {
        ev.accepted = true;
        released = nullptr;
    });
    released->focus = true;
    key_event release{key_code::backspace};
    release.type = key_event_type::release;
    view.send_key_event(release);
    REQUIRE_FALSE(released);
}

namespace {
class oversized_painter : public item
{
protected:
    void draw(gfx::context ctx) override
    {
        SkPaint paint;
        paint.setColor(SK_ColorRED);
        ctx.canvas->drawRect(SkRect::MakeXYWH(-10, -10, 40, 40), paint);
    }
};
} // namespace

TEST_CASE("Clip bounds the item's own painting", "[scene]")
{
    runtime host_runtime;
    scene view{40, 40};
    auto painter = view.content_item()->add<oversized_painter>();
    painter->x = 10;
    painter->y = 10;
    painter->width = 10;
    painter->height = 10;

    raster_target target{40, 40, 1};
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(pixel_at(target, 5, 5) == rgba{0xff, 0, 0, 0xff});

    painter->clip = true;
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(pixel_at(target, 5, 5).a == 0);
    REQUIRE(pixel_at(target, 15, 15) == rgba{0xff, 0, 0, 0xff});
}

TEST_CASE("A disabled checked check box greys out its indicator", "[scene]")
{
    runtime host_runtime;
    scene view{120, 18};
    auto box = view.content_item()->add<check_box>();
    box->width = 120;
    box->height = 18;
    box->checked = true;
    raster_target target{120, 18, 1};

    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 3, 15) == opaque(light_theme().accent));

    box->enabled = false;
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(pixel_at(target, 3, 15) ==
            opaque(light_theme().foreground_disabled));
}
