#include <circle/controls/combo_box.hpp>
#include <circle/controls/popup.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

class driven_combo_box : public combo_box
{
public:
    void click(float x, float y)
    {
        event ev;
        ev.type = event_type::pointer;
        ev.pointer.type = pointer_event_type::press;
        ev.pointer.position = {x, y};
        ev.pointer.button = mouse_button::left;
        ev.pointer.buttons = mouse_buttons::left;
        on_event(ev);

        ev.pointer.type = pointer_event_type::release;
        ev.pointer.buttons = mouse_buttons::none;
        on_event(ev);
    }

    void key(key_code code)
    {
        key_event ev{code};
        key_pressed(ev);
    }
};

} // namespace

TEST_CASE("combo box selects the first item and publishes current text")
{
    trackable<combo_box> combo;
    REQUIRE(combo->current_index == -1);
    REQUIRE(combo->current_text->empty());

    combo->model = std::vector<std::string>{"One", "Two", "Three"};
    REQUIRE(combo->count == 3);
    REQUIRE(combo->text_at(1) == "Two");
    REQUIRE(combo->text_at(-1).empty());
    REQUIRE(combo->text_at(3).empty());
    REQUIRE(combo->current_index == 0);
    REQUIRE(combo->current_text == "One");

    combo->current_index = 2;
    REQUIRE(combo->current_text == "Three");
}

TEST_CASE("combo box repairs its index when the model shrinks")
{
    trackable<combo_box> combo;
    property<int> count = BIND_EQ(combo->count);
    combo->model = std::vector<std::string>{"One", "Two", "Three"};
    combo->current_index = 2;
    combo->model = std::vector<std::string>{"Only"};

    REQUIRE(*count == 1);
    REQUIRE(combo->current_index == 0);
    REQUIRE(combo->current_text == "Only");

    combo->model = std::vector<std::string>{};
    REQUIRE(*count == 0);
    REQUIRE(combo->current_index == -1);
    REQUIRE(combo->current_text->empty());
    REQUIRE_FALSE(combo->popup_open);
}

TEST_CASE("combo box selects the first item when the string model is replaced")
{
    trackable<combo_box> combo;
    property<int> selected{2};
    combo->model = std::vector<std::string>{"One", "Two", "Three"};
    combo->current_index = BIND_EQ(selected);
    int activations = 0;
    combo->activated += [&] { ++activations; };

    combo->model = std::vector<std::string>{"One", "Two", "Three"};
    REQUIRE(combo->current_index == 2);

    combo->model = std::vector<std::string>{"First", "Second", "Third"};
    REQUIRE(combo->current_index == 0);
    REQUIRE(combo->current_text == "First");
    selected = 1;
    REQUIRE(combo->current_index == 1);
    REQUIRE(combo->current_text == "Second");

    combo->model = std::vector<std::string>{"First", "Second"};
    REQUIRE(combo->current_index == 0);
    REQUIRE(combo->current_text == "First");
    REQUIRE(activations == 0);
}

TEST_CASE("combo box keeps an assigned index without a current item")
{
    trackable<combo_box> combo;
    combo->model = std::vector<std::string>{"One", "Two", "Three"};
    combo->current_index = -1;
    REQUIRE(combo->current_index == -1);
    REQUIRE(combo->current_text->empty());

    combo->current_index = 5;
    REQUIRE(combo->current_index == 5);
    REQUIRE(combo->current_text->empty());

    combo->current_index = 1;
    REQUIRE(combo->current_text == "Two");
    combo->current_index = -1;
    combo->model = std::vector<std::string>{"Alpha", "Beta"};
    REQUIRE(combo->current_index == 0);
    REQUIRE(combo->current_text == "Alpha");
}

TEST_CASE("combo box opens by mouse and exposes popup hit target")
{
    runtime host_runtime;
    scene host{400, 300};
    auto combo = make_ptr<driven_combo_box>();
    host.content_item()->add(combo);
    combo->width = 160;
    combo->height = 36;
    combo->model = std::vector<std::string>{"One", "Two"};

    combo->click(10, 10);
    REQUIRE(combo->popup_open);
    REQUIRE(detail::popup_of(host.overlay()->find_mouse_target(10, 44)));

    combo->click(10, 10);
    REQUIRE_FALSE(combo->popup_open);
}

TEST_CASE("combo box tracks popup dismissal")
{
    runtime host_runtime;
    scene host{400, 300};
    auto combo = make_ptr<driven_combo_box>();
    host.content_item()->add(combo);
    combo->model = std::vector<std::string>{"One", "Two"};
    combo->click(10, 10);
    REQUIRE(combo->popup_open);

    auto* popup = detail::popup_of(
        host.overlay()->find_mouse_target(5, *combo->height + 5));
    REQUIRE(popup);
    popup->close();

    REQUIRE_FALSE(combo->popup_open);
}

TEST_CASE("combo box keyboard navigation activates selections")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    int activated = -1;
    combo.activated += [&](int index) { activated = index; };

    combo.key(key_code::down);
    REQUIRE(combo.current_index == 1);
    REQUIRE(activated == 1);

    std::vector<int> highlights;
    combo.highlighted += [&](int index) { highlights.push_back(index); };
    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    REQUIRE(combo.highlighted_index == 1);
    combo.key(key_code::down);
    REQUIRE(combo.highlighted_index == 2);
    REQUIRE(combo.current_index == 1);
    REQUIRE(highlights == std::vector<int>{2});
    combo.key(key_code::return_key);
    REQUIRE(combo.highlighted_index == -1);
    REQUIRE(combo.current_index == 2);
    REQUIRE(combo.current_text == "Three");
    REQUIRE(activated == 2);
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE(
    "combo box keeps current index and popup bindings when it changes them")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    property<int> index_source{0};
    property<bool> open_source{false};
    combo.current_index = BIND_EQ(index_source);
    combo.popup_open = BIND_EQ(open_source);

    combo.key(key_code::down);
    REQUIRE(combo.current_index == 1);
    index_source = 2;
    REQUIRE(combo.current_index == 2);

    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::up);
    combo.key(key_code::return_key);
    REQUIRE(combo.current_index == 1);
    REQUIRE_FALSE(combo.popup_open);
    index_source = 0;
    REQUIRE(combo.current_index == 0);
    open_source = true;
    REQUIRE(combo.popup_open);
}

TEST_CASE("combo box escape dismisses its popup")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::escape);
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box arrow keys stop at the ends without activating")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One", "Two"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    int activations = 0;
    combo.activated += [&](int) { ++activations; };

    combo.key(key_code::up);
    REQUIRE(combo.current_index == 0);
    REQUIRE(activations == 0);
    combo.key(key_code::down);
    combo.key(key_code::down);
    REQUIRE(combo.current_index == 1);
    REQUIRE(activations == 1);
}

TEST_CASE("combo box jumps with Home, End and first letters like Qt")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"Apple", "Banana", "Blueberry",
                                           "Cherry", "Date"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    int activations = 0;
    combo.activated += [&](int) { ++activations; };

    std::string trace;
    for (const auto key : {key_code::end, key_code::home, key_code::b,
                           key_code::b, key_code::b, key_code::z})
    {
        combo.key(key);
        trace += std::to_string(*combo.current_index);
    }
    REQUIRE(trace == "401211");
    REQUIRE(activations == 5);
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box opens on Space but not on Return like Qt")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One", "Two"};
    host.content_item()->add(owned_combo);
    combo.focus = true;
    combo.key(key_code::return_key);
    REQUIRE_FALSE(combo.popup_open);
    combo.key(key_code::keypad_enter);
    REQUIRE_FALSE(combo.popup_open);
    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::down);
    combo.key(key_code::keypad_enter);
    REQUIRE_FALSE(combo.popup_open);
    REQUIRE(combo.current_index == 1);
}

TEST_CASE("combo box popup without a current item starts at the first one")
{
    runtime host_runtime;
    scene host{400, 300};
    auto owned_combo = make_ptr<driven_combo_box>();
    auto& combo = *owned_combo;
    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    combo.current_index = -1;
    host.content_item()->add(owned_combo);
    combo.focus = true;

    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::up);
    combo.key(key_code::return_key);
    REQUIRE_FALSE(combo.popup_open);
    REQUIRE(combo.current_index == -1);

    combo.key(key_code::space);
    combo.key(key_code::down);
    combo.key(key_code::return_key);
    REQUIRE(combo.current_index == 0);
}

TEST_CASE("ComboBox closes its overlay when its owner tree becomes hidden")
{
    runtime host_runtime;
    scene host{400, 300};
    auto dialog = host.content_item()->add<popup>();
    dialog->modal = true;
    auto panel = dialog->add<item>();
    auto combo = panel->add<combo_box>();
    combo->model = std::vector<std::string>{"Pulse", "Continuous", "Sensor"};

    dialog->open();
    combo->popup_open = true;
    REQUIRE(combo->popup_open);
    REQUIRE_FALSE(combo->active_focus);
    SECTION("hiding the combo box")
    {
        combo->visible = false;
    }
    SECTION("hiding the intermediate parent")
    {
        panel->visible = false;
    }
    SECTION("closing the parent popup")
    {
        dialog->close();
    }
    SECTION("reparenting the combo box into a hidden item")
    {
        auto hidden = dialog->add<item>();
        hidden->visible = false;
        hidden->add(combo);
    }
    REQUIRE_FALSE(combo->popup_open);
    REQUIRE(combo->current_index == 0);
    panel->add(combo);
    panel->visible = true;
    combo->visible = true;
    dialog->open();
    combo->popup_open = true;
    REQUIRE(combo->popup_open);
    dialog->close();
    REQUIRE_FALSE(combo->popup_open);
}

TEST_CASE("combo box clips long text before its indicator like Qt")
{
    runtime host_runtime;
    scene view{300, 140};
    auto box = view.content_item()->add<combo_box>();
    box->width = 120;
    box->height = 32;
    box->model = std::vector<std::string>{std::string(40, 'W')};
    box->current_index = 0;

    raster_target target{300, 140};
    const auto background = view.theme->window_background;
    const auto unpainted = [&](int left, int top, int right, int bottom) {
        for (int y = top; y < bottom; ++y)
        {
            const auto* row =
                static_cast<const std::uint8_t*>(target.pixels()) +
                y * target.row_bytes();
            for (int x = left; x < right; ++x)
            {
                const auto* p = row + x * 4;
                if (p[0] != background.r || p[1] != background.g ||
                    p[2] != background.b)
                {
                    return false;
                }
            }
        }
        return true;
    };
    REQUIRE(view.render(target) == render_result::rendered);
    CHECK(unpainted(124, 0, 300, 32));

    box->popup_open = true;
    REQUIRE(view.render(target) == render_result::rendered);
    CHECK(unpainted(124, 0, 300, 140));
}

namespace {
struct country
{
    std::string name;
    int code{};
};
} // namespace

TEST_CASE("ComboBox shows and follows a list model")
{
    // Measured with Qt Quick Controls 6.10.
    runtime host_runtime;
    trackable<vector_model<country>> countries{
        std::vector<country>{{"b", 1}, {"c", 2}, {"d", 3}}};
    combo_box combo;
    int activations{};
    combo.activated += [&](int) { ++activations; };
    combo.set_model(countries, &country::name);
    REQUIRE(*combo.count == 3);
    REQUIRE(*combo.current_index == 0);
    REQUIRE(*combo.current_text == "b");

    combo.current_index = 1;
    countries->insert(0, {"a", 0});
    REQUIRE(*combo.current_index == 1);
    REQUIRE(*combo.current_text == "b");
    countries->update(1, [](country& changed) { changed.name = "B"; });
    REQUIRE(*combo.current_text == "B");
    REQUIRE(combo.text_at(3) == "d");
    REQUIRE(combo.find("d") == 3);
    REQUIRE(combo.find("D") == -1);
    countries->remove(1, 2);
    REQUIRE(*combo.count == 2);
    REQUIRE(*combo.current_text == "d");
    countries->remove(1);
    REQUIRE(*combo.current_index == 1);
    REQUIRE(combo.current_text->empty());
    countries->clear();
    REQUIRE(*combo.current_index == -1);
    REQUIRE(*combo.count == 0);
    countries->append({"x", 9});
    REQUIRE(*combo.current_index == -1);
    REQUIRE(*combo.count == 1);
    countries->reset({{"p", 1}, {"q", 2}});
    REQUIRE(*combo.current_index == -1);
    REQUIRE(combo.text_at(1) == "q");
    REQUIRE(activations == 0);
}

TEST_CASE("ComboBox replaces and releases its model")
{
    runtime host_runtime;
    combo_box combo;
    {
        trackable<vector_model<std::string>> names{
            std::vector<std::string>{"one", "two"}};
        combo.set_model(names);
        REQUIRE(*combo.current_text == "one");
        combo.model = {"other"};
        names->append("three");
        REQUIRE(*combo.count == 1);
        REQUIRE(*combo.current_text == "other");
        combo.set_model(names);
        REQUIRE(*combo.count == 3);
        REQUIRE(combo.model->empty());
    }
    REQUIRE(*combo.count == 0);
    REQUIRE(*combo.current_index == -1);

    trackable<vector_model<int>> numbers{std::vector<int>{4, 5}};
    combo.set_model(numbers, [](int value) { return std::to_string(value); });
    REQUIRE(*combo.current_text == "4");
    combo.set_model(nullptr);
    REQUIRE(*combo.count == 0);
}
