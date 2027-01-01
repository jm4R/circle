#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <string>
#include <vector>

using namespace circle;

namespace {
struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 300, 300};
    item& content{*view.content_item()};
};

constexpr color warning{0xd0, 0x30, 0x30};
} // namespace

TEST_CASE("an adjusted theme reaches the item and its descendants")
{
    fixture test;
    auto panel = test.content.add<item>();
    auto inside = panel->add<item>()->add<label>();
    auto outside = test.content.add<label>();
    auto field = panel->add<text_field>();
    auto own = panel->add<label>();
    own->color = black;
    panel->adjust_theme([](theme& value) {
        value.foreground = warning;
        value.control_font_size = 30;
    });
    REQUIRE(*inside->color == warning);
    REQUIRE(*inside->font.pixel_size == 30);
    REQUIRE(*field->color == warning);
    REQUIRE(*field->font.pixel_size == 30);
    REQUIRE(*own->color == black);
    REQUIRE(*outside->color == light_theme().foreground);

    // Values left alone follow the scene.
    test.view.theme = dark_theme();
    REQUIRE(*inside->color == warning);
    REQUIRE(panel->resolved_theme().surface == dark_theme().surface);
    REQUIRE(*outside->color == dark_theme().foreground);

    auto late = panel->add<label>();
    REQUIRE(*late->color == warning);
    test.content.add(late);
    REQUIRE(*late->color == dark_theme().foreground);

    panel->adjust_theme({});
    REQUIRE(*inside->color == dark_theme().foreground);
    REQUIRE(*inside->font.pixel_size == light_theme().control_font_size);
}

TEST_CASE("adjusted themes nest")
{
    fixture test;
    auto outer = test.content.add<item>();
    auto inner = outer->add<button>();
    outer->adjust_theme([](theme& value) { value.control_height = 50; });
    REQUIRE(*inner->implicit_height == 50);
    inner->adjust_theme([](theme& value) { value.control_height += 10; });
    REQUIRE(*inner->implicit_height == 60);
    outer->adjust_theme([](theme& value) { value.control_height = 70; });
    REQUIRE(*inner->implicit_height == 80);
}

TEST_CASE("popups start from the theme of the scene")
{
    // Measured with Qt Quick Controls 6.10.
    fixture test;
    auto panel = test.content.add<item>();
    panel->adjust_theme([](theme& value) { value.foreground = warning; });
    auto dialog = panel->add<popup>();
    auto text = dialog->add<label>();
    dialog->open();
    REQUIRE(*text->color == light_theme().foreground);
    dialog->adjust_theme([](theme& value) { value.foreground = warning; });
    REQUIRE(*text->color == warning);
}

TEST_CASE("the theme sets the font of controls")
{
    fixture test;
    auto plain = test.content.add<button>();
    auto bold = test.content.add<button>();
    plain->text = bold->text = "Wide label text";
    bold->adjust_theme(
        [](theme& value) { value.control_font_weight = font_weight::bold; });
    REQUIRE(*bold->implicit_width > *plain->implicit_width);

    auto name = test.content.add<label>();
    auto field = test.content.add<text_field>();
    auto changed = light_theme();
    changed.control_font_family = "Some family";
    changed.control_font_weight = font_weight::medium;
    REQUIRE(changed != light_theme());
    test.view.theme = changed;
    REQUIRE(*name->font.family == "Some family");
    REQUIRE(*name->font.weight == font_weight::medium);
    REQUIRE(*field->font.family == "Some family");
    REQUIRE(*field->font.weight == font_weight::medium);
}

TEST_CASE("the list of a ComboBox looks like the box")
{
    fixture test;
    auto combo = test.content.add<combo_box>();
    combo->model = std::vector<std::string>{"a", "b"};
    combo->adjust_theme([](theme& value) { value.surface = warning; });
    combo->popup_open = true;
    bool found{};
    for (const auto& child : test.view.overlay()->children())
    {
        for (const auto& panel : child->children())
        {
            found = found || panel->resolved_theme().surface == warning;
        }
    }
    REQUIRE(found);
    test.view.theme = dark_theme();
    REQUIRE(*combo->popup_open);
}
