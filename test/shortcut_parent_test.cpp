#include <catch2/catch.hpp>

#include <circle/all.hpp>

namespace {

void press(circle::scene& scene, char letter)
{
    circle::key_event key{static_cast<circle::key_code>(letter)};
    key.modifiers = circle::key_modifiers::left_control;
    scene.send_key_event(key);
}

int saved_count{};

COMPONENT(circle::item, editor)
{
    BODY(editor)
    {
        CHILD(circle::shortcut, save)
        {
            obj.sequence = "Ctrl+S";
            obj.activated += [] { ++saved_count; };
        }
    }
};

} // namespace

TEST_CASE("shortcut declared in a component follows its scene")
{
    // Measured with Qt Quick 6.10.
    circle::runtime runtime;
    circle::scene first{runtime, 100, 100};
    circle::scene second{runtime, 100, 100};
    saved_count = 0;
    circle::item_ptr component = first.content_item()->add<editor>();
    press(first, 's');
    REQUIRE(saved_count == 1);

    component->visible = false;
    press(first, 's');
    component->visible = true;
    component->enabled = false;
    press(first, 's');
    component->enabled = true;
    REQUIRE(saved_count == 3);

    second.content_item()->add(component);
    press(first, 's');
    REQUIRE(saved_count == 3);
    press(second, 's');
    REQUIRE(saved_count == 4);
}

TEST_CASE("window shortcuts work inside the popup that blocks the others")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 200, 200};
    int outside{};
    int inside{};
    auto outer = scene.content_item()->add<circle::shortcut>();
    outer->sequence = "Ctrl+S";
    outer->activated += [&] { ++outside; };
    auto dialog = scene.content_item()->add<circle::popup>();
    dialog->modal = true;
    auto inner = (*dialog->content_item)->add<circle::shortcut>();
    inner->sequence = "Ctrl+I";
    inner->activated += [&] { ++inside; };

    dialog->open();
    press(scene, 's');
    press(scene, 'i');
    REQUIRE(outside == 0);
    REQUIRE(inside == 1);

    auto above = scene.content_item()->add<circle::popup>();
    above->modal = true;
    above->open();
    press(scene, 'i');
    REQUIRE(inside == 1);
    above->close();
    dialog->close();
    press(scene, 's');
    REQUIRE(outside == 1);
}
