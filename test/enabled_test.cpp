#include <circle/controls/button.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/diagnostics.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <string>
#include <vector>

using namespace circle;

namespace {
struct nested_items
{
    runtime host_runtime;
    scene view{300, 200};
    tracking_ptr<item> a = view.content_item()->add<item>();
    tracking_ptr<item> b = a->add<item>();
    tracking_ptr<item> c = b->add<item>();
    std::string log;

    nested_items()
    {
        const auto watch = [this](char name, item& value) {
            value.enabled.value_changed().connect([this, name](bool enabled) {
                log += name;
                log += enabled ? '+' : '-';
            });
        };
        watch('a', *a);
        watch('b', *b);
        watch('c', *c);
    }

    // Notifications since the last call and what the nested items report.
    void expect(const std::string& notifications, bool b_enabled,
                bool c_enabled)
    {
        CHECK(log == notifications);
        CHECK(*b->enabled == b_enabled);
        CHECK(*c->enabled == c_enabled);
        log.clear();
    }
};
} // namespace

// Values and notification order were measured with Qt Quick 6.10.3.
TEST_CASE_METHOD(nested_items, "enabled includes the ancestors", "[enabled]")
{
    a->enabled = false;
    expect("c-b-a-", false, false);
    a->enabled = true;
    expect("c+b+a+", true, true);
    b->enabled = false;
    expect("c-b-", false, false);
    a->enabled = false;
    expect("a-", false, false);
    a->enabled = true;
    expect("a+", false, false);
}

TEST_CASE_METHOD(nested_items, "enabled remembers values assigned while hidden",
                 "[enabled]")
{
    a->enabled = false;
    log.clear();
    b->enabled = false;
    expect("", false, false);
    a->enabled = true;
    expect("a+", false, false);

    a->enabled = false;
    log.clear();
    b->enabled = true;
    expect("", false, false);
    a->enabled = true;
    expect("c+b+a+", true, true);
}

TEST_CASE_METHOD(nested_items, "enabled follows reparenting", "[enabled]")
{
    auto disabled = view.content_item()->add<item>();
    disabled->enabled = false;
    disabled->add(b);
    expect("c-b-", false, false);
    a->add(b);
    expect("c+b+", true, true);

    auto outside = make_ptr<item>();
    auto parent = make_ptr<item>();
    parent->enabled = false;
    parent->add(outside);
    REQUIRE_FALSE(outside->enabled);
    parent.reset();
    REQUIRE(outside->enabled);
}

TEST_CASE_METHOD(nested_items, "enabled bindings survive a disabled ancestor",
                 "[enabled]")
{
    property<bool> source{true};
    c->enabled = BIND_EQ(source);
    property<bool> copy = BIND_EQ(c->enabled);
    a->enabled = false;
    REQUIRE_FALSE(copy);
    source = false;
    source = true;
    REQUIRE_FALSE(c->enabled);
    a->enabled = true;
    REQUIRE(c->enabled);
    REQUIRE(copy);
    source = false;
    REQUIRE_FALSE(c->enabled);
}

TEST_CASE_METHOD(nested_items, "enabled handlers can change the tree",
                 "[enabled]")
{
    SECTION("destroy a sibling")
    {
        auto sibling = make_ptr<item>();
        b->add(sibling);
        c->enabled.value_changed().connect([&](bool) { sibling.reset(); });
        a->enabled = false;
        REQUIRE_FALSE(sibling);
    }
    SECTION("destroy the item being notified")
    {
        auto owned = make_ptr<item>();
        b->add(owned);
        owned->enabled.value_changed().connect([&](bool) { owned.reset(); });
        SECTION("by its ancestor")
        {
            a->enabled = false;
        }
        SECTION("by moving it")
        {
            auto disabled = view.content_item()->add<item>();
            disabled->enabled = false;
            disabled->add(owned);
        }
        REQUIRE_FALSE(owned);
    }
    SECTION("enable the ancestor again")
    {
        c->enabled.value_changed().connect([&](bool value) {
            if (!value)
            {
                a->enabled = true;
            }
        });
        a->enabled = false;
        REQUIRE(a->enabled);
        REQUIRE(b->enabled);
        REQUIRE(c->enabled);
    }
}

TEST_CASE("Controls follow a disabled group", "[enabled]")
{
    runtime host_runtime;
    scene view{300, 200};
    auto group = view.content_item()->add<item>();
    auto caption = group->add<label>();
    auto action = group->add<button>();
    auto number = group->add<spin_box>();
    auto field = group->add<text_field>();
    auto popup = group->add<circle::popup>();
    auto option = popup->add<button>();
    const auto palette = light_theme();
    field->force_active_focus();

    group->enabled = false;
    REQUIRE(*caption->color == palette.foreground_disabled);
    REQUIRE(*field->color == palette.foreground_disabled);
    REQUIRE_FALSE(action->enabled);
    REQUIRE_FALSE(action->is_mouse_target());
    REQUIRE_FALSE(number->increase_button()->enabled);
    REQUIRE_FALSE(field->active_focus);
    REQUIRE(field->focus);
    REQUIRE(popup->enabled);
    REQUIRE(option->enabled);

    group->enabled = true;
    REQUIRE(*caption->color == palette.foreground);
    REQUIRE(*field->color == palette.foreground);
    REQUIRE(field->active_focus);
    REQUIRE(action->is_mouse_target());
    REQUIRE(number->increase_button()->enabled);
    REQUIRE_FALSE(number->decrease_button()->enabled);
}

TEST_CASE("Enabling a group keeps focus that moved elsewhere", "[enabled]")
{
    runtime host_runtime;
    scene view{300, 200};
    auto group = view.content_item()->add<item>();
    auto field = group->add<text_field>();
    auto other = view.content_item()->add<text_field>();
    field->force_active_focus();
    group->enabled = false;
    SECTION("to another item")
    {
        other->force_active_focus();
        group->enabled = true;
        REQUIRE(other->active_focus);
        REQUIRE_FALSE(field->focus);
    }
    SECTION("nowhere while the group is hidden")
    {
        group->visible = false;
        group->enabled = true;
        REQUIRE_FALSE(field->active_focus);
    }
}

TEST_CASE("An intercepted enabled is reported and left alone", "[enabled]")
{
    std::vector<std::string> messages;
    auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { messages.push_back(value.message); });
    auto parent = make_ptr<item>();
    auto child = parent->add<item>();
    auto own = child->enabled.intercept([](change_request<bool>&) {});
    parent->enabled = false;
    parent->enabled = true;
    set_diagnostic_handler(std::move(previous));
    REQUIRE(child->enabled);
    REQUIRE(messages.size() == 1);
}
