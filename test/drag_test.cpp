#include <circle/drag.hpp>
#include <circle/drop_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/drag_session.hpp"

#include <catch2/catch.hpp>

#include <string>
#include <vector>

using namespace circle;

namespace {

struct area_log
{
    std::vector<std::string> events;

    void watch(drop_area& area, const std::string& name)
    {
        area.entered += [this, name](drag_event& event) {
            events.push_back(name + " entered " +
                             std::to_string(static_cast<int>(event.x)));
        };
        area.position_changed += [this, name](drag_event& event) {
            events.push_back(name + " moved " +
                             std::to_string(static_cast<int>(event.x)));
        };
        area.exited += [this, name] { events.push_back(name + " exited"); };
        area.dropped +=
            [this, name](drag_event&) { events.push_back(name + " dropped"); };
    }
};

tracking_ptr<drop_area> add_area(scene& view, unit x, unit width,
                                 std::vector<std::string> keys = {})
{
    auto area = view.content_item->add<drop_area>();
    area->x = x;
    area->width = width;
    area->height = 100;
    area->keys = std::move(keys);
    return area;
}

} // namespace

TEST_CASE("Drag delivers enter, move, exit and drop to drop areas")
{
    runtime host_runtime;
    scene view{400, 200};
    auto left = add_area(view, 0, 100, {"tile"});
    auto right = add_area(view, 200, 100);
    area_log log;
    log.watch(*left, "left");
    log.watch(*right, "right");
    right->dropped += [](drag_event& event) {
        REQUIRE(event.text() == "payload");
        event.accept(drop_action::copy);
    };

    auto tile = view.content_item->add<item>();
    tile->x = 10;
    tile->y = 10;
    tile->width = 20;
    tile->height = 20;
    auto& tile_drag = tile->attached<drag>();
    tile_drag.keys = {"tile"};
    tile_drag.hot_spot = point{10, 10};
    tile_drag.mime_data = mime_data_map{{"text/plain", "payload"}};
    REQUIRE(tile_drag.source == item_ptr{tile});

    tile_drag.active = true;
    REQUIRE(tile_drag.target == item_ptr{left});
    REQUIRE(left->contains_drag);
    REQUIRE(left->drag.source == item_ptr{tile});

    tile->x = 30;
    REQUIRE(left->drag.x == 40);

    tile->x = 210;
    REQUIRE(tile_drag.target == item_ptr{right});
    REQUIRE_FALSE(left->contains_drag);

    REQUIRE(tile_drag.drop() == drop_action::copy);
    REQUIRE_FALSE(tile_drag.active);
    REQUIRE_FALSE(*tile_drag.target);
    REQUIRE_FALSE(right->contains_drag);

    REQUIRE(log.events == std::vector<std::string>{
                              "left entered 20", "left moved 40", "left exited",
                              "right entered 20", "right dropped"});

    log.events.clear();
    tile_drag.start();
    REQUIRE(right->contains_drag);
    tile_drag.cancel();
    REQUIRE_FALSE(right->contains_drag);
    REQUIRE(log.events ==
            std::vector<std::string>{"right entered 20", "right exited"});
}

TEST_CASE("Drop areas filter drags by keys and by their entered handler")
{
    runtime host_runtime;
    scene view{400, 200};
    auto lower = add_area(view, 0, 100);
    auto keyed = add_area(view, 0, 100, {"other"});
    auto picky = add_area(view, 0, 100);
    picky->entered += [](drag_event& event) { event.accepted = false; };

    auto tile = view.content_item->add<item>();
    tile->width = 10;
    tile->height = 10;
    auto inner = tile->add<drop_area>();
    inner->width = 10;
    inner->height = 10;

    auto& tile_drag = tile->attached<drag>();
    tile_drag.keys = {"tile"};
    tile_drag.active = true;
    REQUIRE(tile_drag.target == item_ptr{lower});
    REQUIRE_FALSE(keyed->contains_drag);
    REQUIRE_FALSE(picky->contains_drag);
    REQUIRE_FALSE(inner->contains_drag);

    REQUIRE(tile_drag.drop() == drop_action::ignore);
    REQUIRE_FALSE(lower->contains_drag);
}

TEST_CASE("Drag events expose text, html and URL data")
{
    drag_event event;
    event.mime_data = {{"text/uri-list", "file:///a.txt\r\n# note\nfile:///b"},
                       {"text/html", "<b>x</b>"}};
    REQUIRE(event.has_urls());
    REQUIRE(event.urls() ==
            std::vector<std::string>{"file:///a.txt", "file:///b"});
    REQUIRE(event.has_html());
    REQUIRE(event.html() == "<b>x</b>");
    REQUIRE_FALSE(event.has_text());

    event.proposed_action = drop_action::move;
    event.accept_proposed_action();
    REQUIRE(event.accepted);
    REQUIRE(event.action == drop_action::move);
}

TEST_CASE("External drops reach drop areas once their data is known")
{
    runtime host_runtime;
    scene view{400, 200};
    auto files = add_area(view, 0, 100, {"text/uri-list"});
    auto any = add_area(view, 200, 100);
    std::vector<std::string> dropped_urls;
    files->dropped += [&](drag_event& event) {
        dropped_urls = event.urls();
        REQUIRE_FALSE(event.source);
        event.accept_proposed_action();
    };
    std::string dropped_text;
    any->dropped += [&](drag_event& event) { dropped_text = event.text(); };

    detail::external_drop file_drop{view, {50, 50}};
    file_drop.move({50, 50});
    REQUIRE_FALSE(files->contains_drag);
    file_drop.add_file("/tmp/my file.txt");
    file_drop.finish();
    REQUIRE(dropped_urls ==
            std::vector<std::string>{"file:///tmp/my%20file.txt"});
    REQUIRE_FALSE(files->contains_drag);

    detail::external_drop text_drop{view, {0, 0}};
    text_drop.move({250, 50});
    REQUIRE(any->contains_drag);
    text_drop.add_text("Zażółć");
    text_drop.finish();
    REQUIRE(dropped_text == "Zażółć");

    int exits = 0;
    any->exited += [&] { ++exits; };
    detail::external_drop abandoned{view, {0, 0}};
    abandoned.move({250, 50});
    REQUIRE(any->contains_drag);
    abandoned.finish();
    REQUIRE_FALSE(any->contains_drag);
    REQUIRE(exits == 1);

    detail::external_drop without_hover{view, {250, 50}};
    without_hover.add_text("no hover");
    without_hover.finish();
    REQUIRE(dropped_text == "no hover");
}

TEST_CASE("File URLs are absolute and percent-encoded")
{
    REQUIRE(detail::file_url("/a b/ż.txt") == "file:///a%20b/%C5%BC.txt");
    REQUIRE(detail::file_url("C:\\Users\\x.txt") == "file:///C:/Users/x.txt");
}
