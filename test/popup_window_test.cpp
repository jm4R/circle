#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/popup.hpp>
#include <circle/rectangle.hpp>
#include <circle/text_input.hpp>
#include <circle/window.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}

std::pair<int, int> rendered_text_bounds(circle::text_input& value, int height)
{
    constexpr int width = 100;
    const auto info = SkImageInfo::MakeN32Premul(width, height);
    auto surface = SkSurfaces::Raster(info);
    require(static_cast<bool>(surface), "Could not create text test surface");
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);

    value.width = width;
    value.height = height;
    circle::gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    value.render_source(ctx);

    std::vector<SkColor> pixels(static_cast<std::size_t>(width * height));
    require(
        surface->readPixels(info, pixels.data(), width * sizeof(SkColor), 0, 0),
        "Could not read rendered text pixels");

    int top = std::numeric_limits<int>::max();
    int bottom = -1;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            if (SkColorGetA(pixels[static_cast<std::size_t>(y * width + x)]) >
                0)
            {
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    require(bottom >= top, "Text edit did not render any text");
    return {top, bottom};
}

} // namespace

TEST_CASE("Popup, dialog focus and text layout checks")
{
    using namespace circle;

    application app;
    window win{640, 480};

    auto default_popup = make_ptr<popup>();
    auto popup_content = default_popup->add<rectangle>();
    popup_content->implicit_width = 160;
    popup_content->implicit_height = 80;
    default_popup->padding = 0;
    default_popup->set_parent(win.content_item());
    require(*default_popup->width == 160.0f && *default_popup->height == 80.0f,
            "Popup lost its implicit size after theme propagation");

    auto sized_dialog = make_ptr<dialog>();
    sized_dialog->standard_buttons = dialog::ok | dialog::cancel;
    sized_dialog->set_parent(win.content_item());
    require(*sized_dialog->width == *sized_dialog->implicit_width &&
                *sized_dialog->height == *sized_dialog->implicit_height &&
                *sized_dialog->width >=
                    *(*sized_dialog->footer)->implicit_width,
            "Dialog lost its implicit size after theme propagation");
    const auto dialog_width = *sized_dialog->width;
    const auto dialog_height = *sized_dialog->height;
    require(*sized_dialog->standard_button(dialog::ok)->y >= 0 &&
                *sized_dialog->standard_button(dialog::ok)->y +
                        *sized_dialog->standard_button(dialog::ok)->height <=
                    *sized_dialog->height,
            "Dialog accept button extends outside its surface");
    require(
        *sized_dialog->standard_button(dialog::cancel)->y >= 0 &&
            *sized_dialog->standard_button(dialog::cancel)->y +
                    *sized_dialog->standard_button(dialog::cancel)->height <=
                *sized_dialog->height,
        "Dialog reject button extends outside its surface");

    sized_dialog->anchors.center_in(win.overlay());
    require(*sized_dialog->x == (640 - dialog_width) / 2 &&
                *sized_dialog->y == (480 - dialog_height) / 2,
            "Dialog was not centered in the overlay before opening");
    sized_dialog->open();
    require(sized_dialog->parent() == win.content_item(),
            "Opening a dialog changed its parent");
    require(*sized_dialog->x == (640 - dialog_width) / 2 &&
                *sized_dialog->y == (480 - dialog_height) / 2,
            "Dialog moved when attached to the overlay");
    win.width = 800;
    win.height = 600;
    require(*sized_dialog->x == (800 - dialog_width) / 2 &&
                *sized_dialog->y == (600 - dialog_height) / 2,
            "Dialog did not remain centered after window resize");
    sized_dialog->close();

    auto previous = make_ptr<button>();
    previous->width = 80;
    previous->height = 32;
    win.content_item()->add(previous);
    previous->focus = true;

    auto value = make_ptr<popup>();
    value->width = 120;
    value->height = 60;
    value->focus = true;
    value->set_parent(win.content_item());
    value->open_at(20, 30);

    require(detail::popup_of(win.overlay()->find_mouse_target(25, 35)) ==
                value.get(),
            "Popup did not win hit testing above window content");
    require(detail::popup_of(win.active_focus_item().get()) == value.get(),
            "Popup did not take focus");

    value->close();
    require(win.active_focus_item().get() == previous.get(),
            "Popup did not restore previous focus");

    value->modal = true;
    value->open_at(20, 30);
    auto* outside = win.overlay()->find_mouse_target(2, 2);
    require(outside && outside != previous.get() && !detail::popup_of(outside),
            "Modal popup did not block input outside its bounds");

    trackable<text_input> editor;
    editor->vertical_alignment = text_input::align_vcenter;
    editor->font.pixel_size = 16;
    editor->color = black;
    editor->text = "Circle";
    const auto compact_bounds = rendered_text_bounds(*editor, 40);
    const auto tall_bounds = rendered_text_bounds(*editor, 80);
    const int top_shift = tall_bounds.first - compact_bounds.first;
    const int bottom_shift = tall_bounds.second - compact_bounds.second;
    require(top_shift >= 19 && top_shift <= 21,
            "Text did not stay vertically centered when height changed");
    require(bottom_shift >= 19 && bottom_shift <= 21,
            "Text baseline did not follow vertical centering");
}
