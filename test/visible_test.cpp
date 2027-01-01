#include <circle/controls/dialog.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/progress_bar.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/diagnostics.hpp>
#include <circle/grid_layout.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/row.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/stack_layout.hpp>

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
            value.visible.value_changed().connect([this, name](bool shown) {
                log += name;
                log += shown ? '+' : '-';
            });
        };
        watch('a', *a);
        watch('b', *b);
        watch('c', *c);
    }

    void expect(const std::string& notifications, bool b_visible,
                bool c_visible)
    {
        CHECK(log == notifications);
        CHECK(*b->visible == b_visible);
        CHECK(*c->visible == c_visible);
        log.clear();
    }
};
} // namespace

// Values and notification order were measured with Qt Quick 6.10.3.
TEST_CASE_METHOD(nested_items, "visible includes the ancestors", "[visible]")
{
    a->visible = false;
    expect("c-b-a-", false, false);
    b->visible = false;
    expect("", false, false);
    a->visible = true;
    expect("a+", false, false);
    a->visible = false;
    b->visible = true;
    expect("a-", false, false);
    a->visible = true;
    expect("c+b+a+", true, true);
}

TEST_CASE_METHOD(nested_items, "visible follows reparenting", "[visible]")
{
    auto hidden = view.content_item()->add<item>();
    hidden->visible = false;
    hidden->add(b);
    expect("c-b-", false, false);
    a->add(b);
    expect("c+b+", true, true);

    auto outside = make_ptr<item>();
    auto parent = make_ptr<item>();
    parent->visible = false;
    parent->enabled = false;
    parent->add(outside);
    REQUIRE_FALSE(outside->visible);
    parent.reset();
    REQUIRE(outside->visible);
    REQUIRE(outside->enabled);
}

TEST_CASE_METHOD(nested_items, "visible bindings survive a hidden ancestor",
                 "[visible]")
{
    property<bool> source{true};
    c->visible = BIND_EQ(source);
    a->visible = false;
    source = false;
    source = true;
    REQUIRE_FALSE(c->visible);
    a->visible = true;
    REQUIRE(c->visible);
    source = false;
    REQUIRE_FALSE(c->visible);
}

TEST_CASE_METHOD(nested_items, "visible handlers can destroy the item",
                 "[visible]")
{
    auto owned = make_ptr<item>();
    b->add(owned);
    owned->visible.value_changed().connect([&](bool) { owned.reset(); });
    SECTION("notified by its ancestor")
    {
        a->visible = false;
    }
    SECTION("while it is moved")
    {
        auto hidden = view.content_item()->add<item>();
        hidden->visible = false;
        hidden->add(owned);
    }
    REQUIRE_FALSE(owned);
}

TEST_CASE("Containers keep their size inside a hidden parent", "[visible]")
{
    runtime host_runtime;
    scene view{400, 300};
    auto page = view.content_item()->add<item>();
    const auto fill = [](item& container) {
        std::vector<item_ptr> children;
        for (int index = 0; index < 2; ++index)
        {
            auto child = container.add<item>();
            child->implicit_width = 20;
            child->implicit_height = 10;
            children.push_back(child);
        }
        return children;
    };
    const auto check = [&](item& container, const auto& extent) {
        auto children = fill(container);
        view.content_item()->polish_tree();
        CHECK(extent() == 40);
        page->visible = false;
        view.content_item()->polish_tree();
        CHECK(extent() == 40);
        // Changes made while hidden count at once.
        children[1]->visible = false;
        container.polish_tree();
        CHECK(extent() == 20);
        children[1]->visible = true;
        container.polish_tree();
        CHECK(extent() == 40);
        children[0]->visible = false;
        page->visible = true;
        view.content_item()->polish_tree();
        CHECK(extent() == 20);
        CHECK_FALSE(children[0]->visible);
        CHECK(children[1]->visible);
    };
    SECTION("row")
    {
        auto box = page->add<row>();
        check(*box, [&] { return *box->implicit_width; });
    }
    SECTION("row_layout")
    {
        auto box = page->add<row_layout>();
        box->spacing = 0;
        check(*box, [&] { return *box->implicit_width; });
    }
    SECTION("grid_layout")
    {
        auto box = page->add<grid_layout>();
        box->columns = 2;
        box->column_spacing = 0;
        check(*box, [&] { return *box->implicit_width; });
    }
}

TEST_CASE("children_width counts children of a hidden parent", "[visible]")
{
    auto page = make_ptr<item>();
    auto child = page->add<item>();
    child->width = 30;
    child->height = 10;
    int changes = 0;
    page->child_visibility_changed += [&] { ++changes; };
    page->visible = false;
    CHECK(page->children_width == 30);
    CHECK(changes == 0);
    child->visible = false;
    CHECK(page->children_width == 0);
    CHECK(changes == 1);
    page->visible = true;
    CHECK(page->children_width == 0);
    CHECK(changes == 1);
}

TEST_CASE("stack_layout pages switched while hidden show later", "[visible]")
{
    runtime host_runtime;
    scene view{200, 200};
    auto page = view.content_item()->add<item>();
    auto stack = page->add<stack_layout>();
    auto first = stack->add<item>();
    auto second = stack->add<item>();
    auto inner = second->add<item>();
    view.content_item()->polish_tree();
    REQUIRE(first->visible);
    REQUIRE_FALSE(inner->visible);
    page->visible = false;
    stack->current_index = 1;
    view.content_item()->polish_tree();
    CHECK_FALSE(inner->visible);
    page->visible = true;
    view.content_item()->polish_tree();
    CHECK_FALSE(first->visible);
    CHECK(second->visible);
    CHECK(inner->visible);
}

TEST_CASE("Popup content is visible only while the popup is", "[visible]")
{
    runtime host_runtime;
    scene view{300, 300};
    auto page = view.content_item()->add<item>();
    auto value = page->add<popup>();
    auto content = value->add<item>();
    CHECK_FALSE(content->visible);
    value->open();
    CHECK(content->visible);
    // As in Qt Quick, a popup does not follow its parent.
    page->visible = false;
    CHECK(value->visible);
    CHECK(content->visible);
    value->close();
    CHECK_FALSE(content->visible);
}

TEST_CASE("A closed dialog counts its parts in the implicit size", "[visible]")
{
    runtime host_runtime;
    dialog value;
    value.title = "Title";
    value.standard_buttons = dialog_button_box::ok;
    const auto full = *value.implicit_height;
    (*value.footer)->visible = false;
    CHECK(*value.implicit_height < full);
    (*value.footer)->visible = true;
    CHECK(*value.implicit_height == full);
}

TEST_CASE("An indeterminate progress_bar on a hidden page sleeps", "[visible]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto page = view.content_item()->add<item>();
    auto bar = page->add<progress_bar>();
    bar->indeterminate = true;
    REQUIRE(host_runtime.state().next_timer);
    page->visible = false;
    CHECK_FALSE(host_runtime.state().next_timer);
    page->visible = true;
    CHECK(host_runtime.state().next_timer);
}

TEST_CASE("Showing a page returns the active focus it still requests",
          "[visible]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto page = view.content_item()->add<item>();
    auto field = page->add<text_field>();
    field->force_active_focus();
    page->visible = false;
    CHECK_FALSE(field->active_focus);
    page->visible = true;
    CHECK(field->active_focus);
}

TEST_CASE("An intercepted visible is reported and left alone", "[visible]")
{
    std::vector<std::string> messages;
    auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { messages.push_back(value.message); });
    auto parent = make_ptr<item>();
    auto child = parent->add<item>();
    auto own = child->visible.intercept([](change_request<bool>&) {});
    parent->visible = false;
    parent->visible = true;
    set_diagnostic_handler(std::move(previous));
    REQUIRE(child->visible);
    REQUIRE(messages.size() == 1);
}
