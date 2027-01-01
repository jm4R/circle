#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/utils/font_database.hpp>

#include "private/standard_fonts/standard_fonts.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkGraphics.h>
#include <include/core/SkTypeface.h>

#include <catch2/catch.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

using namespace circle;

TEST_CASE("Last font database releases strike caches without disturbing live "
          "runtimes",
          "[runtime][fonts][lifetime]")
{
    auto owner = std::make_unique<runtime>();
    {
        scene view{*owner, 128, 64};
        auto label = view.content_item()->add<text>();
        label->text = "Font lifetime";
        label->font.pixel_size = 24;
        REQUIRE(view.snapshot());
    }
    const auto warmed = SkGraphics::GetFontCacheUsed();
    REQUIRE(warmed > 0);
    {
        runtime other;
        REQUIRE(runtime::current() == owner.get());
    }
    REQUIRE(SkGraphics::GetFontCacheUsed() >= warmed);
    owner.reset();
    REQUIRE(SkGraphics::GetFontCacheUsed() == 0);
}

TEST_CASE("Moving a font database retains its cache lifetime registration",
          "[runtime][fonts][lifetime]")
{
    runtime host;
    font descriptor;
    font_database first;
    const auto original = first.get(descriptor);
    REQUIRE(original.typeface);
    font_database second{std::move(first)};
    font_database third;
    third = std::move(second);
    REQUIRE(third.get(descriptor).typeface == original.typeface);
    REQUIRE(host.fonts().get(descriptor).typeface == original.typeface);
}

TEST_CASE("An emergency family without registered fonts is skipped",
          "[runtime][fonts]")
{
    runtime host;
    font_database fonts;
    font descriptor;
    const auto expected = fonts.get(descriptor).typeface;
    REQUIRE(expected);

    font_database with_emergency;
    with_emergency.set_emergency_family("Roboto");
    REQUIRE(with_emergency.get(descriptor).typeface == expected);
}

TEST_CASE("A registered font is found by its name in any case")
{
    runtime service;
    font_database fonts;
    fonts.add_memory(reinterpret_cast<const std::byte*>(Roboto_Bold_ttf),
                     Roboto_Bold_ttf_len);
    font wanted;
    for (const std::string family : {"Roboto", "roboto", "ROBOTO"})
    {
        wanted.family = family;
        const auto found = fonts.get(wanted);
        REQUIRE(found.typeface);
        // Another Roboto would have the normal weight that is asked for.
        CHECK(found.typeface->isBold());
    }
}

TEST_CASE("The emergency family replaces only fonts that are missing")
{
    runtime service;
    font_database fonts;
    fonts.add_memory(reinterpret_cast<const std::byte*>(Roboto_BoldItalic_ttf),
                     Roboto_BoldItalic_ttf_len);
    fonts.set_emergency_family("Roboto");
    font wanted;
    wanted.family = "No such family";
    REQUIRE(fonts.get(wanted).typeface);
    CHECK(fonts.get(wanted).typeface->isItalic());

    font_database added;
    added.add_memory(reinterpret_cast<const std::byte*>(Roboto_BoldItalic_ttf),
                     Roboto_BoldItalic_ttf_len);
    wanted.family = "";
    // Without an emergency family the default font stays that of the system.
    CHECK(added.get(wanted).typeface == service.fonts().get(wanted).typeface);
}

TEST_CASE("Upright glyphs lean where a font has no italics")
{
    runtime service;
    const auto add = [](font_database& fonts, unsigned char* data,
                        unsigned size) {
        fonts.add_memory(reinterpret_cast<const std::byte*>(data), size);
    };
    font wanted;
    wanted.family = "Roboto";
    wanted.pixel_size = 20;

    font_database upright;
    add(upright, Roboto_Regular_ttf, Roboto_Regular_ttf_len);
    CHECK_FALSE(upright.get(wanted).oblique);
    wanted.italic = true;
    const auto leaning = upright.get(wanted);
    CHECK(leaning.oblique);
    CHECK(detail::make_sk_font(leaning).getSkewX() < 0);

    font_database complete;
    add(complete, Roboto_Regular_ttf, Roboto_Regular_ttf_len);
    add(complete, Roboto_Italic_ttf, Roboto_Italic_ttf_len);
    CHECK_FALSE(complete.get(wanted).oblique);
    CHECK(detail::make_sk_font(complete.get(wanted)).getSkewX() == 0);
}

TEST_CASE("Text without italics in its font is drawn leaning")
{
    runtime service;
    service.fonts().add_memory(
        reinterpret_cast<const std::byte*>(Roboto_Regular_ttf),
        Roboto_Regular_ttf_len);
    scene view{60, 40};
    auto label = view.content_item()->add<text>();
    label->font.family = "Roboto";
    label->font.pixel_size = 32;
    label->text = "l";
    // The leftmost dark pixel of a row, scanning the single stem.
    const auto stem_at = [&](int row) {
        const auto pixels = view.snapshot().read_pixels();
        for (std::uint32_t x = 0; x < pixels.width; ++x)
        {
            const auto value =
                pixels.data[static_cast<std::size_t>(row) * pixels.row_bytes +
                            x * 4];
            if (static_cast<unsigned>(value) < 128)
            {
                return static_cast<int>(x);
            }
        }
        return -1;
    };
    REQUIRE(stem_at(12) >= 0);
    CHECK(stem_at(12) == stem_at(26));
    label->font.italic = true;
    CHECK(stem_at(12) > stem_at(26));
}
