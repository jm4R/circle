#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <string>
#include <vector>

using namespace circle;

// Measured with Qt Quick Controls 6.10.

namespace {

struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 400, 400};
    tracking_ptr<combo_box> box{view.content_item()->add<combo_box>()};
    tracking_ptr<text_field> other{view.content_item()->add<text_field>()};
    std::string events;

    fixture()
    {
        other->y = 300;
        box->model =
            std::vector<std::string>{"Banana", "Apple", "apricot", "Cherry"};
        box->editable = true;
        box->width = 160;
        box->accepted += [this] {
            events += "accepted " + std::to_string(*box->current_index) + " " +
                      *box->edit_text + ";";
        };
        box->activated += [this](int index) {
            events += "activated " + std::to_string(index) + ";";
        };
        box->force_active_focus();
    }

    text_input& editor()
    {
        for (const auto& child : box->children())
        {
            if (auto* found = dynamic_cast<text_input*>(child.get()))
            {
                return *found;
            }
        }
        FAIL("no editor");
        throw 0;
    }
    void key(key_code code)
    {
        key_event event{code};
        view.send_key_event(event);
    }
    void type(const std::string& text)
    {
        for (const char letter : text)
        {
            key(static_cast<key_code>(std::tolower(letter)));
            text_input_event event;
            event.text = letter;
            view.send_text_input_event(event);
        }
    }
    void replace(const std::string& text)
    {
        box->select_all();
        type(text);
    }
    std::string selected() { return *editor().selected_text; }
    std::string take_events() { return std::exchange(events, {}); }
};

} // namespace

TEST_CASE("editable combo_box completes the typed text")
{
    std::vector<std::string> edits;
    fixture test;
    auto& box = *test.box;
    REQUIRE(*box.edit_text == "Banana");
    REQUIRE(*test.editor().active_focus);
    box.edit_text.value_changed() +=
        [&](const std::string& value) { edits.push_back(value); };
    test.replace("ap");
    REQUIRE(*box.edit_text == "apple");
    REQUIRE(test.selected() == "ple");
    REQUIRE(*test.editor().cursor_position == 2);
    test.type("r");
    REQUIRE(*box.edit_text == "apricot");
    REQUIRE(test.selected() == "icot");
    REQUIRE(edits == std::vector<std::string>{"apple", "apricot"});
    REQUIRE(*box.current_index == 0);
    test.key(key_code::return_key);
    REQUIRE(*box.current_index == 2);
    REQUIRE(test.take_events() == "accepted 2 apricot;");

    test.replace("BAN");
    REQUIRE(*box.edit_text == "BANana");
    test.key(key_code::backspace);
    REQUIRE(*box.edit_text == "BAN");
    REQUIRE(test.selected().empty());
    test.key(key_code::backspace);
    REQUIRE(*box.edit_text == "BA");
    test.replace("apple");
    REQUIRE(*box.edit_text == "apple");
    REQUIRE(test.selected().empty());
}

TEST_CASE("editable combo_box completes letters outside ASCII")
{
    fixture test;
    test.box->model = std::vector<std::string>{"żółw", "żaba"};
    test.box->select_all();
    text_input_event event;
    event.text = "ża";
    test.view.send_text_input_event(event);
    REQUIRE(*test.box->edit_text == "żaba");
    REQUIRE(test.selected() == "ba");
    test.key(key_code::return_key);
    REQUIRE(*test.box->current_index == 1);
}

TEST_CASE("editable combo_box accepts a text without a row")
{
    fixture test;
    auto& box = *test.box;
    test.replace("xyz");
    REQUIRE(*box.current_index == 0);
    test.key(key_code::return_key);
    REQUIRE(test.take_events() == "accepted 0 xyz;");
    REQUIRE(*box.current_index == -1);
    REQUIRE(*box.edit_text == "xyz");

    // The documented use of accepted: add the new text as a row.
    trackable<vector_model<std::string>> rows{
        std::vector<std::string>{"one", "two"}};
    box.set_model(rows);
    REQUIRE(*box.edit_text == "one");
    box.accepted += [&] {
        if (box.find(*box.edit_text) < 0)
        {
            rows->append(*box.edit_text);
        }
    };
    test.replace("three");
    test.key(key_code::return_key);
    REQUIRE(*box.count == 3);
    REQUIRE(*box.current_index == 2);
    REQUIRE(*box.current_text == "three");
    REQUIRE(*box.edit_text == "three");
}

TEST_CASE("editable combo_box selects the typed row when it loses focus")
{
    fixture test;
    auto& box = *test.box;
    test.replace("che");
    test.other->force_active_focus();
    REQUIRE(*box.current_index == 3);
    REQUIRE(*box.edit_text == "Cherry");
    REQUIRE(test.take_events() == "activated 3;");

    box.force_active_focus();
    REQUIRE(*test.editor().active_focus);
    test.replace("zzz");
    test.other->force_active_focus();
    REQUIRE(*box.current_index == 3);
    REQUIRE(*box.edit_text == "zzz");
    REQUIRE(test.take_events().empty());
}

TEST_CASE("editable combo_box keeps the arrow keys for the rows")
{
    fixture test;
    auto& box = *test.box;
    test.replace("qq");
    test.key(key_code::down);
    REQUIRE(*box.edit_text == "Apple");
    test.key(key_code::up);
    REQUIRE(*box.edit_text == "Banana");
    REQUIRE(test.take_events() == "activated 1;activated 0;");
    test.key(key_code::home);
    REQUIRE(*box.current_index == 0);
    REQUIRE(*test.editor().cursor_position == 0);
    test.key(key_code::end);
    test.type(" ");
    REQUIRE(*box.edit_text == "Banana ");
    REQUIRE_FALSE(*box.popup_open);

    box.popup_open = true;
    test.type("b");
    REQUIRE(*box.edit_text == "Banana ");
    test.key(key_code::down);
    test.key(key_code::return_key);
    REQUIRE_FALSE(*box.popup_open);
    REQUIRE(*box.current_index == 1);
    REQUIRE(*box.edit_text == "Apple");
}

TEST_CASE("edit_text of a combo_box follows the current row")
{
    fixture test;
    auto& box = *test.box;
    box.current_index = 1;
    REQUIRE(*test.editor().text == "Apple");
    box.edit_text = "Cherry";
    REQUIRE(*test.editor().text == "Cherry");
    REQUIRE(*box.current_index == 1);
    box.current_index = -1;
    REQUIRE(box.edit_text->empty());
    box.model = std::vector<std::string>{"one", "two"};
    REQUIRE(*box.edit_text == "one");

    box.editable = false;
    REQUIRE_FALSE(*test.editor().visible);
    REQUIRE(*box.active_focus);
    test.key(key_code::t);
    REQUIRE(*box.current_index == 1);
    box.editable = true;
    REQUIRE(*test.editor().active_focus);
    REQUIRE(*test.editor().text == "two");
}

TEST_CASE("editable combo_box validates its text")
{
    fixture test;
    auto& box = *test.box;
    trackable<int_validator> digits;
    digits->bottom = 0;
    digits->top = 9;
    box.model = std::vector<std::string>{"0", "1", "2"};
    box.validator = digits;
    REQUIRE(*box.acceptable_input);
    test.replace("12");
    REQUIRE(*box.edit_text == "1");
    box.edit_text = "50";
    REQUIRE_FALSE(*box.acceptable_input);
    test.key(key_code::return_key);
    REQUIRE(test.take_events().empty());
    REQUIRE(*box.current_index == 0);
}

TEST_CASE("the indicator of an editable combo_box opens its list")
{
    fixture test;
    const auto click = [&](float x) {
        pointer_event pointer;
        pointer.position = {x, 18};
        pointer.button = mouse_button::left;
        pointer.type = pointer_event_type::press;
        test.view.send_pointer_event(pointer);
        pointer.type = pointer_event_type::release;
        test.view.send_pointer_event(pointer);
    };
    test.other->force_active_focus();
    click(30);
    REQUIRE(*test.editor().active_focus);
    REQUIRE_FALSE(*test.box->popup_open);
    click(152);
    REQUIRE(*test.box->popup_open);
}
