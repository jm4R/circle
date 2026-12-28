#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/utils/font_database.hpp>

#include <include/core/SkGraphics.h>

#include <catch2/catch.hpp>

#include <memory>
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
    with_emergency.set_emergency_familly("Roboto");
    REQUIRE(with_emergency.get(descriptor).typeface == expected);
}
