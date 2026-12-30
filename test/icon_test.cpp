#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/menu_item.hpp>
#include <circle/controls/tab_button.hpp>
#include <circle/diagnostics.hpp>
#include <circle/image_cache.hpp>
#include <circle/item.hpp>
#include <circle/runtime.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkStream.h>
#include <include/core/SkSurface.h>
#include <include/encode/SkPngEncoder.h>

#include <catch2/catch.hpp>

#include "sk_color_pixel.hpp"
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using namespace circle;

namespace {

struct temporary_png
{
    temporary_png(int width, int height, SkColor fill)
        : path{std::filesystem::temp_directory_path() /
               ("circle-icon-" +
                std::to_string(std::chrono::steady_clock::now()
                                   .time_since_epoch()
                                   .count()) +
                "-" + std::to_string(width) + "x" + std::to_string(height) +
                ".png")}
    {
        const auto surface =
            SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width, height));
        surface->getCanvas()->clear(fill);
        const auto encoded = SkPngEncoder::Encode(
            nullptr, surface->makeImageSnapshot().get(), {});
        REQUIRE(encoded);
        SkFILEWStream stream(path.string().c_str());
        REQUIRE(stream.write(encoded->data(), encoded->size()));
    }
    ~temporary_png()
    {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    std::string source() const { return path.string(); }

    std::filesystem::path path;
};

class diagnostic_capture
{
public:
    diagnostic_capture()
        : previous_{set_diagnostic_handler(
              [this](const diagnostic& value) { messages.push_back(value); })}
    {
    }
    ~diagnostic_capture() { set_diagnostic_handler(std::move(previous_)); }

    std::vector<diagnostic> messages;

private:
    diagnostic_handler previous_;
};

SkColor sk(color value)
{
    return SkColorSetARGB(value.a, value.r, value.g, value.b);
}

struct rendering
{
    explicit rendering(item& target)
        : surface{SkSurfaces::Raster(
              SkImageInfo::MakeN32Premul(static_cast<int>(*target.width),
                                         static_cast<int>(*target.height)))}
    {
        REQUIRE(surface);
        surface->getCanvas()->clear(SK_ColorTRANSPARENT);
        gfx::context context;
        context.canvas = surface->getCanvas();
        context.surface = surface.get();
        context.runtime_service = runtime::current();
        target.render(context);
    }

    SkColor pixel(int x, int y) const
    {
        SkColor result{};
        REQUIRE(surface->readPixels(sk_color_pixel_info(), &result,
                                    sizeof(result), x, y));
        return result;
    }

    // The smallest rectangle holding every pixel of exactly this colour.
    std::optional<SkIRect> bounds_of(SkColor wanted) const
    {
        return bounds_where([&](SkColor value) { return value == wanted; });
    }

    // The bounds of antialiased text: pixels away from the edges that are
    // neither the background nor the icon's colour.
    std::optional<SkIRect> text_bounds(SkColor icon_color) const
    {
        const SkColor background = pixel(margin, margin);
        return bounds_where([&](SkColor value) {
            return value != background && value != icon_color;
        });
    }

    template <typename Predicate>
    std::optional<SkIRect> bounds_where(Predicate matches) const
    {
        std::optional<SkIRect> found;
        for (int y = margin; y < surface->height() - margin; ++y)
        {
            for (int x = margin; x < surface->width() - margin; ++x)
            {
                if (!matches(pixel(x, y)))
                {
                    continue;
                }
                const auto point = SkIRect::MakeXYWH(x, y, 1, 1);
                if (found)
                {
                    found->join(point);
                }
                else
                {
                    found = point;
                }
            }
        }
        return found;
    }

    // Skips the background's border and rounded corners.
    static constexpr int margin = 4;
    sk_sp<SkSurface> surface;
};

} // namespace

TEST_CASE("icon defaults match QML AbstractButton and the Basic style")
{
    trackable<check_box> box;
    REQUIRE(box->icon.name->empty());
    REQUIRE(box->icon.source->empty());
    REQUIRE(*box->icon.width == 0);
    REQUIRE(*box->icon.height == 0);
    REQUIRE(box->icon.color->is_transparent());
    REQUIRE(*box->icon.cache);
    REQUIRE(*box->display == abstract_button::text_beside_icon);

    trackable<button> push;
    trackable<menu_item> entry;
    trackable<tab_button> tab;
    for (abstract_button* control :
         std::vector<abstract_button*>{push.get(), entry.get(), tab.get()})
    {
        REQUIRE(*control->icon.width == 24);
        REQUIRE(*control->icon.height == 24);
        REQUIRE(*control->display == abstract_button::text_beside_icon);
    }
    REQUIRE(*push->icon.color == light_theme().foreground);
    REQUIRE(*entry->icon.color == light_theme().foreground);
    REQUIRE(*tab->icon.color == light_theme().foreground);

    diagnostic_capture diagnostics;
    int changes = 0;
    push->icon.value_changed.connect([&](const icon&) { ++changes; });
    push->icon.source = "a.png";
    push->icon.width = 16;
    push->icon.name = "edit-copy";
    REQUIRE(changes == 3);
}

TEST_CASE("button icon_label layout matches the Basic IconLabel")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    const auto palette = light_theme();
    trackable<button> control;
    control->text = "A rather long label";
    const unit text_only_width = *control->implicit_width;
    const unit text_only_height = *control->implicit_height;
    REQUIRE(text_only_height == palette.control_height);

    control->icon.source = square.source();
    REQUIRE(*control->implicit_width ==
            Approx(text_only_width + 16 + palette.item_spacing));
    REQUIRE(*control->implicit_height == text_only_height);

    control->display = abstract_button::text_only;
    REQUIRE(*control->implicit_width == Approx(text_only_width));

    control->display = abstract_button::icon_only;
    REQUIRE(*control->implicit_width == 72);
    REQUIRE(*control->implicit_height == palette.control_height);

    control->display = abstract_button::text_under_icon;
    REQUIRE(*control->implicit_width == Approx(text_only_width));
    const unit text_height =
        *control->implicit_height - 16 - palette.item_spacing - 6 * 2;
    REQUIRE(text_height > 10);
    REQUIRE(text_height < 30);

    SECTION("an icon without an image adds no spacing")
    {
        diagnostic_capture diagnostics;
        control->display = abstract_button::text_beside_icon;
        control->icon.source = "/nonexistent/circle-icon.png";
        REQUIRE(*control->implicit_width == Approx(text_only_width));
        REQUIRE(diagnostics.messages.size() == 1);
        REQUIRE(diagnostics.messages.front().category ==
                diagnostic_category::resources);
    }
}

TEST_CASE("icon images scale down to fit icon size but never up like Qt")
{
    runtime host;
    temporary_png wide{48, 32, SK_ColorBLUE};
    temporary_png narrow{16, 8, SK_ColorBLUE};
    trackable<button> control;
    control->display = abstract_button::icon_only;
    const auto palette = light_theme();
    const auto content_width = [&] {
        return *control->implicit_width - palette.horizontal_padding * 2;
    };
    control->icon.source = wide.source();
    control->icon.width = 0;
    control->icon.height = 0;
    REQUIRE(content_width() == 48);
    REQUIRE(*control->implicit_height == 32 + 12);

    control->icon.width = 24;
    control->icon.height = 24;
    REQUIRE(*control->implicit_height == palette.control_height);
    control->display = abstract_button::text_beside_icon;
    control->text = "Some text to widen the button";
    const unit with_fitted_icon = *control->implicit_width;
    control->icon.width = 100;
    control->icon.height = 100;
    REQUIRE(*control->implicit_width == Approx(with_fitted_icon + 24));

    control->icon.source = narrow.source();
    control->icon.width = 0;
    control->icon.height = 4;
    const unit with_half_icon = *control->implicit_width;
    control->icon.height = 8;
    REQUIRE(*control->implicit_width == Approx(with_half_icon + 8));
}

TEST_CASE("button icon is tinted with icon.color like Qt's IconImage")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<button> control;
    control->display = abstract_button::icon_only;
    control->icon.source = square.source();
    control->width = 100;
    control->height = 40;

    const auto palette = light_theme();
    {
        const rendering frame{*control};
        const auto icon_area = frame.bounds_of(sk(palette.foreground));
        REQUIRE(icon_area);
        REQUIRE(*icon_area == SkIRect::MakeXYWH(42, 12, 16, 16));
    }

    control->highlighted = true;
    REQUIRE(*control->icon.color == palette.foreground_on_accent);
    REQUIRE(rendering{*control}.pixel(50, 20) ==
            sk(palette.foreground_on_accent));

    control->icon.color = color(255, 0, 0);
    control->highlighted = false;
    REQUIRE(*control->icon.color == color(255, 0, 0));
    REQUIRE(rendering{*control}.pixel(50, 20) == SK_ColorRED);

    control->icon.color = color(0, 0, 0, 0);
    REQUIRE(rendering{*control}.pixel(50, 20) == SK_ColorBLUE);
}

TEST_CASE("icon.color follows the style's effective enabled state")
{
    trackable<item> parent;
    auto control = parent->add<button>();
    REQUIRE(*control->icon.color == light_theme().foreground);
    parent->enabled = false;
    REQUIRE(*control->icon.color == light_theme().foreground_disabled);
    parent->enabled = true;
    REQUIRE(*control->icon.color == light_theme().foreground);
}

TEST_CASE("button places the icon above centred text when under the icon")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<button> control;
    control->text = "Label";
    control->icon.source = square.source();
    control->icon.color = color(255, 0, 0);
    control->display = abstract_button::text_under_icon;
    control->width = 200;
    control->height = 100;
    const auto palette = light_theme();
    const unit text_height =
        *control->implicit_height - 16 - palette.item_spacing - 12;

    const rendering frame{*control};
    const auto icon_area = frame.bounds_of(SK_ColorRED);
    REQUIRE(icon_area);
    const int expected_top = static_cast<int>(
        std::round((100 - (16 + palette.item_spacing + text_height)) / 2));
    REQUIRE(*icon_area == SkIRect::MakeXYWH(92, expected_top, 16, 16));
    const auto text_area = frame.text_bounds(SK_ColorRED);
    REQUIRE(text_area);
    REQUIRE(text_area->top() >= icon_area->bottom() + palette.item_spacing - 1);
    REQUIRE(std::abs((text_area->left() + text_area->right()) / 2 - 100) <= 2);
}

TEST_CASE("menu_item shows its icon left-aligned before the text")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<menu_item> entry;
    entry->text = "Copy";
    const unit text_only_width = *entry->implicit_width;
    entry->icon.source = square.source();
    entry->icon.color = color(255, 0, 0);
    entry->width = 300;
    entry->height = *entry->implicit_height;
    REQUIRE(*entry->implicit_height == light_theme().popup_item_height);
    REQUIRE(*entry->implicit_width >= text_only_width);

    const auto palette = light_theme();
    const unit content_left = palette.horizontal_padding * 2 + 12;
    {
        const auto icon_area = rendering{*entry}.bounds_of(SK_ColorRED);
        REQUIRE(icon_area);
        REQUIRE(icon_area->left() == static_cast<int>(content_left));
        REQUIRE(icon_area->width() == 16);
    }

    entry->text = "A long menu entry";
    entry->display = abstract_button::text_under_icon;
    entry->height = *entry->implicit_height;
    REQUIRE(*entry->implicit_height > palette.popup_item_height);
    const rendering frame{*entry};
    const auto icon_area = frame.bounds_of(SK_ColorRED);
    const auto text_area = frame.text_bounds(SK_ColorRED);
    REQUIRE(icon_area);
    REQUIRE(text_area);
    // IconLabel left-aligns the column and centres the icon over the text.
    REQUIRE(icon_area->left() > static_cast<int>(content_left) + 10);
    REQUIRE(std::abs((icon_area->left() + icon_area->right()) / 2 -
                     (text_area->left() + text_area->right()) / 2) <= 2);
}

TEST_CASE("tab_button grows to hold its icon")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<tab_button> tab;
    tab->text = "A tab with text";
    const unit text_only_width = *tab->implicit_width;
    tab->icon.source = square.source();
    REQUIRE(*tab->implicit_width ==
            Approx(text_only_width + 16 + light_theme().item_spacing));

    tab->display = abstract_button::text_under_icon;
    REQUIRE(*tab->implicit_width == Approx(text_only_width));
    REQUIRE(*tab->implicit_height > light_theme().control_height);
}

TEST_CASE("icons share decoded images through the image cache")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<button> first;
    trackable<button> second;
    first->icon.source = square.source();
    second->icon.source = square.source();
    REQUIRE(host.images().count() == 1);

    trackable<button> uncached;
    uncached->icon.cache = false;
    temporary_png other{8, 8, SK_ColorBLUE};
    uncached->icon.source = other.source();
    REQUIRE(host.images().count() == 1);
}

TEST_CASE("check_box ignores the icon like the Basic style")
{
    runtime host;
    temporary_png square{16, 16, SK_ColorBLUE};
    trackable<check_box> box;
    box->text = "Option";
    const unit width_before = *box->implicit_width;
    box->icon.source = square.source();
    box->icon.width = 16;
    box->icon.height = 16;
    REQUIRE(*box->implicit_width == width_before);
}
