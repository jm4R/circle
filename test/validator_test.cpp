#include "private/partial_regex.hpp"

#include <circle/diagnostics.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text_input.hpp>
#include <circle/validator.hpp>

#include <catch2/catch.hpp>

#include <string>

using namespace circle;
using detail::partial_regex;

namespace {

validator::state_t check(const validator& value, std::string input)
{
    int position = 0;
    return value.validate(input, position);
}

partial_regex::result match(const std::string& pattern,
                            const std::string& input)
{
    const auto compiled = partial_regex::compile(pattern);
    REQUIRE(compiled);
    return compiled->match(input);
}

void type_text(scene& view, const std::string& value)
{
    text_input_event ev{value};
    view.send_text_input_event(ev);
}

bool press_key(scene& view, key_code key)
{
    key_event ev{key};
    view.send_key_event(ev);
    return ev.accepted;
}

} // namespace

TEST_CASE("Int validator follows QIntValidator states")
{
    int_validator value;
    value.bottom = 10;
    value.top = 250;
    CHECK(check(value, "") == validator::intermediate);
    CHECK(check(value, "+") == validator::intermediate);
    CHECK(check(value, "-") == validator::invalid);
    CHECK(check(value, "5") == validator::intermediate);
    CHECK(check(value, "25") == validator::acceptable);
    CHECK(check(value, "250") == validator::acceptable);
    // Qt 6 keeps overshooting values editable while they have no more
    // characters than the bound.
    CHECK(check(value, "251") == validator::intermediate);
    CHECK(check(value, "999") == validator::intermediate);
    CHECK(check(value, "2510") == validator::invalid);
    CHECK(check(value, "2a") == validator::invalid);
    CHECK(check(value, "99999999999999999999") == validator::invalid);

    value.bottom = -50;
    CHECK(check(value, "-") == validator::intermediate);
    CHECK(check(value, "-49") == validator::acceptable);
    CHECK(check(value, "-51") == validator::invalid);
    CHECK(check(value, "-500") == validator::invalid);
}

TEST_CASE("Double validator limits decimals, notation and magnitude")
{
    double_validator value;
    value.bottom = -10;
    value.top = 100;
    value.decimals = 2;
    CHECK(check(value, ".") == validator::intermediate);
    CHECK(check(value, "3.14") == validator::acceptable);
    CHECK(check(value, "3.141") == validator::invalid);
    CHECK(check(value, "1e1") == validator::acceptable);
    CHECK(check(value, "1e") == validator::intermediate);
    CHECK(check(value, "500") == validator::intermediate);
    CHECK(check(value, "x") == validator::invalid);

    value.notation = double_validator::standard_notation;
    CHECK(check(value, "1e1") == validator::invalid);
    CHECK(check(value, "500") == validator::intermediate);
    CHECK(check(value, "5000") == validator::invalid);
    // QDoubleValidator keeps at most as many integer digits as the widest
    // bound allows, minus one decimal step: 999.99 here.
    CHECK(check(value, "999.99") == validator::intermediate);
    CHECK(check(value, "1000") == validator::invalid);
}

TEST_CASE("Partial regular expressions distinguish prefixes from matches")
{
    CHECK(match("abc", "") == partial_regex::result::partial);
    CHECK(match("abc", "ab") == partial_regex::result::partial);
    CHECK(match("abc", "abc") == partial_regex::result::full);
    CHECK(match("abc", "abd") == partial_regex::result::no_match);
    CHECK(match("^[0-9]{2,3}-\\d+$", "12") == partial_regex::result::partial);
    CHECK(match("^[0-9]{2,3}-\\d+$", "1234") ==
          partial_regex::result::no_match);
    CHECK(match("^[0-9]{2,3}-\\d+$", "123-4") == partial_regex::result::full);
    CHECK(match("(?:red|green)( light)?", "gre") ==
          partial_regex::result::partial);
    CHECK(match("(?:red|green)( light)?", "red light") ==
          partial_regex::result::full);
    CHECK(match("[^a-c]*", "xyz") == partial_regex::result::full);
    CHECK(match("[^a-c]*", "xbz") == partial_regex::result::no_match);
    CHECK(match("a{2}b?", "aa") == partial_regex::result::full);
    CHECK(match("a{2}b?", "aab") == partial_regex::result::full);
    CHECK(match("a{2}b?", "aaa") == partial_regex::result::no_match);
    CHECK(match(".+@.+\\..{2,}", "a@b.c") == partial_regex::result::partial);
    CHECK(match("zażółć", "zażó") == partial_regex::result::partial);
    CHECK(match("x{,2}", "x{,2}") == partial_regex::result::full);
    CHECK_FALSE(partial_regex::compile("(a"));
    CHECK_FALSE(partial_regex::compile("\\1"));
    CHECK_FALSE(partial_regex::compile("a(?=b)"));
    CHECK_FALSE(partial_regex::compile("a*+"));
}

TEST_CASE("Regular expression validator reports invalid patterns")
{
    int reports = 0;
    auto previous =
        set_diagnostic_handler([&](const diagnostic&) { ++reports; });
    regular_expression_validator value;
    value.regular_expression = "[A-Z]{2}\\d{3}";
    CHECK(check(value, "A") == validator::intermediate);
    CHECK(check(value, "AB123") == validator::acceptable);
    CHECK(check(value, "A1") == validator::invalid);
    value.regular_expression = "(";
    set_diagnostic_handler(std::move(previous));
    CHECK(reports == 1);
    CHECK(check(value, "") == validator::intermediate);
    CHECK(check(value, "x") == validator::invalid);
}

TEST_CASE("Text input rejects invalid edits and gates accepted")
{
    runtime host_runtime;
    scene view{400, 100};
    auto input = view.content_item()->add<text_input>();
    auto numbers = make_ptr<int_validator>();
    numbers->bottom = 1;
    numbers->top = 120;
    input->validator = numbers;
    input->focus = true;
    int accepted = 0;
    int finished = 0;
    input->accepted += [&] { ++accepted; };
    input->editing_finished += [&] { ++finished; };

    REQUIRE_FALSE(*input->acceptable_input);
    type_text(view, "4x");
    REQUIRE(input->text.get().empty());
    type_text(view, "4");
    type_text(view, "2");
    type_text(view, "7");
    // Like Qt 6, an overshooting value with top's digit count stays editable.
    REQUIRE(input->text == "427");
    REQUIRE_FALSE(*input->acceptable_input);
    type_text(view, "7");
    REQUIRE(input->text == "427");
    press_key(view, key_code::backspace);
    REQUIRE(input->text == "42");
    REQUIRE(*input->acceptable_input);

    press_key(view, key_code::return_key);
    REQUIRE(accepted == 1);
    REQUIRE(finished == 1);

    input->text = "999";
    REQUIRE(input->text == "999");
    REQUIRE_FALSE(*input->acceptable_input);
    press_key(view, key_code::return_key);
    REQUIRE(accepted == 1);

    input->focus = false;
    REQUIRE(finished == 1);

    numbers->top = 1000;
    REQUIRE(*input->acceptable_input);
    input->validator = tracking_ptr<circle::validator>{};
    input->text = "anything";
    REQUIRE(*input->acceptable_input);
}

TEST_CASE("Input masks place literals, blanks and case conversions")
{
    runtime host_runtime;
    scene view{400, 100};
    auto input = view.content_item()->add<text_input>();
    input->input_mask = ">AA-999;_";
    REQUIRE(input->text == "__-___");
    REQUIRE(*input->cursor_position == 0);
    REQUIRE_FALSE(*input->acceptable_input);
    input->focus = true;

    type_text(view, "a");
    type_text(view, "1");
    REQUIRE(input->text == "A_-___");
    type_text(view, "b");
    REQUIRE(input->text == "AB-___");
    REQUIRE(*input->cursor_position == 3);
    type_text(view, "12");
    type_text(view, "3");
    REQUIRE(input->text == "AB-123");
    REQUIRE(*input->acceptable_input);
    type_text(view, "4");
    REQUIRE(input->text == "AB-123");

    press_key(view, key_code::backspace);
    REQUIRE(input->text == "AB-12_");
    REQUIRE_FALSE(*input->acceptable_input);
    press_key(view, key_code::backspace);
    press_key(view, key_code::backspace);
    REQUIRE(input->text == "AB-___");
    REQUIRE(*input->cursor_position == 3);
    press_key(view, key_code::backspace);
    REQUIRE(input->text == "A_-___");
    REQUIRE(*input->cursor_position == 1);

    input->text = "xy-98";
    REQUIRE(input->text == "XY-98_");
    input->select(0, 6);
    type_text(view, "q");
    REQUIRE(input->text == "Q_-___");

    input->undo();
    REQUIRE(input->text == "XY-98_");
}

TEST_CASE("Optional mask positions and masks combine with validators")
{
    runtime host_runtime;
    scene view{400, 100};
    auto input = view.content_item()->add<text_input>();
    input->input_mask = "009";
    input->focus = true;
    type_text(view, "7");
    REQUIRE(input->text == "7  ");
    REQUIRE_FALSE(*input->acceptable_input);
    input->text = "  7";
    REQUIRE(*input->acceptable_input);

    auto limit = make_ptr<int_validator>();
    limit->top = 5;
    input->validator = limit;
    REQUIRE_FALSE(*input->acceptable_input);
    limit->top = 10;
    REQUIRE(*input->acceptable_input);
    input->select(0, 3);
    type_text(view, "99");
    REQUIRE(input->text == "99 ");
    REQUIRE_FALSE(*input->acceptable_input);
    input->select(0, 3);
    type_text(view, "x");
    REQUIRE(input->text == "99 ");

    input->input_mask = "";
    REQUIRE(input->text == "99 ");
}
