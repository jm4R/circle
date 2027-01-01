#include <circle/controls/tool_button.hpp>
#include <circle/runtime.hpp>

#include "private/context_access.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>

using namespace circle;

namespace {

class probe_tool_button : public tool_button
{
public:
    using tool_button::default_icon_color;
    using tool_button::resolved_theme;

    using tool_button::set_hovered;
    void set_pressed(bool value) { pressed_ = value; }
    using tool_button::set_visual_focus;
};

SkColor sk(color value)
{
    return SkColorSetARGB(value.a, value.r, value.g, value.b);
}

// The pixel between the top edge and the centred content.
SkColor background_pixel(item& target)
{
    const auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(
        static_cast<int>(*target.width), static_cast<int>(*target.height)));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context context;
    context.canvas = surface->getCanvas();
    gfx::runtime_of(context) = runtime::current();
    target.render(context);
    SkColor result{};
    REQUIRE(surface->readPixels(sk_color_pixel_info(), &result, sizeof(result),
                                static_cast<int>(*target.width / 2), 4));
    return result;
}

} // namespace

TEST_CASE("ToolButton has the Basic defaults and a square implicit size")
{
    trackable<probe_tool_button> value;
    const auto palette = value->resolved_theme();
    REQUIRE_FALSE(*value->flat);
    REQUIRE_FALSE(*value->checkable);
    REQUIRE(value->icon.width == 24.0f);
    REQUIRE(value->icon.height == 24.0f);
    REQUIRE(value->display == abstract_button::text_beside_icon);
    REQUIRE(value->focus_policy == focus_policy::strong_focus);
    REQUIRE(value->implicit_width == palette.control_height);
    REQUIRE(value->implicit_height == palette.control_height);

    value->text = "A";
    REQUIRE(value->implicit_width == palette.control_height);

    value->text = "A much longer tool button label";
    REQUIRE(value->implicit_width > palette.control_height);
    REQUIRE(value->implicit_height == palette.control_height);
}

TEST_CASE("ToolButton display icon_only ignores the text size")
{
    trackable<probe_tool_button> value;
    value->text = "A much longer tool button label";
    const unit text_width = *value->implicit_width;
    value->display = abstract_button::icon_only;
    REQUIRE(value->implicit_width == value->resolved_theme().control_height);
    value->display = abstract_button::text_only;
    REQUIRE(value->implicit_width == text_width);
}

TEST_CASE("ToolButton draws the Basic background in every state")
{
    trackable<probe_tool_button> value;
    const auto palette = value->resolved_theme();
    value->width = 40;
    value->height = 40;
    const auto half = [](color value) {
        value.a = static_cast<decltype(value.a)>(value.a / 2);
        return value;
    };
    const auto at_half_opacity = [&](color value) {
        const auto surface =
            SkSurfaces::Raster(SkImageInfo::MakeN32Premul(1, 1));
        surface->getCanvas()->clear(SK_ColorTRANSPARENT);
        SkPaint paint;
        paint.setColor(sk(half(value)));
        surface->getCanvas()->drawPaint(paint);
        SkColor result{};
        REQUIRE(surface->readPixels(sk_color_pixel_info(), &result,
                                    sizeof(result), 0, 0));
        return result;
    };
    REQUIRE(background_pixel(*value) == at_half_opacity(palette.surface));

    value->flat = true;
    REQUIRE(background_pixel(*value) == at_half_opacity(palette.surface));

    value->set_hovered(true);
    REQUIRE(background_pixel(*value) == at_half_opacity(palette.surface));
    value->set_pressed(true);
    REQUIRE(background_pixel(*value) == sk(palette.surface_pressed));
    value->set_pressed(false);
    value->set_hovered(false);

    value->checkable = true;
    value->checked = true;
    REQUIRE(background_pixel(*value) ==
            at_half_opacity(palette.surface_pressed));
    value->checked = false;

    value->highlighted = true;
    REQUIRE(background_pixel(*value) ==
            at_half_opacity(palette.surface_pressed));
    value->highlighted = false;

    value->set_visual_focus(true);
    REQUIRE(background_pixel(*value) == at_half_opacity(palette.surface));
}

TEST_CASE("ToolButton text and icon use the highlight colour with visual focus")
{
    trackable<probe_tool_button> value;
    const auto palette = value->resolved_theme();
    REQUIRE(value->icon.color == palette.foreground);
    value->set_visual_focus(true);
    REQUIRE(value->icon.color == palette.focus);
    value->enabled = false;
    REQUIRE(value->default_icon_color() == palette.foreground_disabled);
}
