#include <circle/drag.hpp>
#include <circle/drop_area.hpp>
#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/drag_session.hpp"

#include <catch2/catch.hpp>

#include <cstddef>
#include <optional>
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
    auto area = view.content_item()->add<drop_area>();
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

    auto tile = view.content_item()->add<item>();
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
    REQUIRE(tile_drag.target == item_ptr{right});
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

    auto tile = view.content_item()->add<item>();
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

TEST_CASE("DropArea matches anchored keys with nonempty UTF-8 wildcards")
{
    runtime host;
    scene view{300, 200};
    auto area = add_area(view, 0, 100);
    auto token = view.content_item()->add<item>();
    auto& transfer = token->attached<drag>();
    const auto matches = [&](std::string pattern, std::string key) {
        area->keys = {std::move(pattern)};
        transfer.keys = {std::move(key)};
        transfer.start();
        const bool entered = area->contains_drag;
        transfer.cancel();
        return entered;
    };

    CHECK(matches("art.wall.*", "art.wall.œuvre"));
    CHECK(matches("art.*.print", "art.wall.large.print"));
    CHECK(matches("art.[2]*", "art.[2]folio"));
    CHECK(matches("**", "é字"));
    CHECK(matches("a*", std::string{"a\0", 2}));
    CHECK_FALSE(matches("art.wall.*", "art.wall."));
    CHECK_FALSE(matches("art.wall.*", "artXwallXphoto"));
    CHECK_FALSE(matches("art.*.print", "art.wall.print.colour"));
    CHECK_FALSE(matches("art.*.print", "art.wall\nlarge.print"));
    CHECK_FALSE(matches("**", "é"));
}

TEST_CASE("DropArea rejects new drags under a disabled ancestor")
{
    runtime host;
    scene view{300, 200};
    auto fallback = add_area(view, 0, 100);
    auto wing = view.content_item()->add<item>();
    wing->enabled = false;
    auto frame = wing->add<item>();
    auto area = frame->add<drop_area>();
    area->width = 100;
    area->height = 100;
    auto token = view.content_item()->add<item>();
    auto& transfer = token->attached<drag>();

    transfer.start();
    REQUIRE(transfer.target == item_ptr{fallback});
    REQUIRE_FALSE(area->contains_drag);
    transfer.cancel();

    wing->enabled = true;
    transfer.start();
    REQUIRE(transfer.target == item_ptr{area});
    REQUIRE(area->contains_drag);
    REQUIRE_FALSE(fallback->contains_drag);
    transfer.cancel();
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

TEST_CASE("Drags carry in-process payloads and binary MIME data")
{
    struct card
    {
        int id;
        std::string title;
    };
    runtime host_runtime;
    scene view{400, 200};
    auto target = add_area(view, 0, 200);
    auto source = view.content_item()->add<item>();
    source->x = 20;
    source->y = 20;
    source->width = 10;
    source->height = 10;
    auto& dragging = source->attached<drag>();
    dragging.payload = drag_payload::make(card{7, "Groceries"});
    dragging.mime_data = mime_data_map{
        {"application/octet-stream", std::string{"\0\x01\xff", 3}}};
    int card_id = 0;
    std::vector<std::byte> bytes;
    target->dropped += [&](drag_event& event) {
        if (const auto* value = event.payload.get<card>())
        {
            card_id = value->id;
        }
        REQUIRE_FALSE(event.payload.get<int>());
        bytes = event.get_data("application/octet-stream");
        event.accept(drop_action::copy);
    };
    drop_action finished = drop_action::ignore;
    dragging.drag_finished += [&](drop_action action) { finished = action; };
    dragging.active = true;
    REQUIRE(dragging.drop() == drop_action::copy);
    REQUIRE(card_id == 7);
    REQUIRE(bytes == std::vector<std::byte>{std::byte{0}, std::byte{1},
                                            std::byte{0xff}});
    REQUIRE(finished == drop_action::copy);
}

TEST_CASE("Automatic drags run host platform drags when available")
{
    struct platform_scene : scene
    {
        using scene::scene;
        bool supported{};
        std::vector<platform_drag_request> requests;
        std::optional<drop_action>
            start_platform_drag(const platform_drag_request& request) override
        {
            requests.push_back(request);
            if (!supported)
            {
                return std::nullopt;
            }
            return drop_action::link;
        }
    };
    runtime host_runtime;
    platform_scene view{400, 200};
    auto source = view.content_item()->add<item>();
    auto& dragging = source->attached<drag>();
    dragging.drag_type = drag::automatic;
    dragging.mime_data = mime_data_map{{"text/plain", "hello"}};
    std::vector<drop_action> finished;
    dragging.drag_finished +=
        [&](drop_action action) { finished.push_back(action); };

    view.supported = true;
    dragging.active = true;
    REQUIRE_FALSE(*dragging.active);
    REQUIRE(view.requests.size() == 1);
    REQUIRE(view.requests[0].mime_data.at("text/plain") == "hello");
    REQUIRE(finished == std::vector<drop_action>{drop_action::link});

    view.supported = false;
    dragging.active = true;
    REQUIRE(*dragging.active);
    REQUIRE(view.requests.size() == 2);
    dragging.active = false;
}

TEST_CASE("MouseArea drag stays active while released drops the Drag")
{
    runtime host;
    scene view{300, 200};
    auto basket = view.content_item()->add<drop_area>();
    basket->x = 150;
    basket->width = 100;
    basket->height = 100;
    int dropped = 0;
    basket->dropped += [&](drag_event&) { ++dropped; };

    auto token = view.content_item()->add<item>();
    token->width = token->height = 40;
    auto& token_drag = token->attached<drag>();
    auto area = token->add<mouse_area>();
    area->width = area->height = 40;
    area->drag.target = token;
    token_drag.active = BIND_EQ(area->drag.active);
    bool active_in_released = false;
    area->released += [&](mouse_event&) {
        active_in_released = *area->drag.active;
        token_drag.drop();
    };

    const auto send = [&](pointer_event_type type, float x) {
        pointer_event ev;
        ev.type = type;
        ev.position = {x, 20};
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        view.send_pointer_event(ev);
    };
    send(pointer_event_type::press, 20);
    for (float x = 40; x <= 200; x += 20)
    {
        send(pointer_event_type::move, x);
    }
    REQUIRE(*area->drag.active);
    send(pointer_event_type::release, 200);

    REQUIRE(active_in_released);
    REQUIRE(dropped == 1);
    REQUIRE_FALSE(*area->drag.active);
}

TEST_CASE("Drag restarts active sequences when metadata changes")
{
    runtime host_runtime;
    scene view{400, 200};
    auto area = add_area(view, 0, 100, {"tile"});
    auto tile = view.content_item()->add<item>();
    tile->width = tile->height = 20;
    auto alias = view.content_item()->add<item>();
    auto& data = tile->attached<drag>();
    data.keys = {"tile"};
    data.supported_actions = drop_action::copy | drop_action::move;
    int enters{}, exits{};
    item_ptr last_source;
    drop_action last_supported{};
    area->entered += [&](drag_event& event) {
        ++enters;
        last_source = event.source;
        last_supported = event.supported_actions;
        event.accepted = (event.supported_actions & drop_action::move) !=
                         drop_action::ignore;
    };
    area->exited += [&] { ++exits; };
    data.start();
    REQUIRE(area->contains_drag);
    REQUIRE(enters == 1);

    SECTION("keys")
    {
        data.keys = {"wrong"};
        REQUIRE_FALSE(area->contains_drag);
        REQUIRE_FALSE(*data.target);
        REQUIRE(exits == 1);
        data.keys = {"tile"};
        REQUIRE(area->contains_drag);
        REQUIRE(data.target == item_ptr{area});
        REQUIRE(enters == 2);
    }
    SECTION("source identity")
    {
        data.source = item_ptr{alias};
        REQUIRE(area->contains_drag);
        REQUIRE(last_source == item_ptr{alias});
        REQUIRE(area->drag.source == item_ptr{alias});
        REQUIRE(enters == 2);
        REQUIRE(exits == 1);
    }
    SECTION("supported actions")
    {
        data.supported_actions = drop_action::copy;
        REQUIRE_FALSE(area->contains_drag);
        REQUIRE_FALSE(*data.target);
        REQUIRE(last_supported == drop_action::copy);
        REQUIRE(enters == 2);
        REQUIRE(exits == 1);
        data.supported_actions = drop_action::copy | drop_action::move;
        REQUIRE(area->contains_drag);
        REQUIRE(data.target == item_ptr{area});
        REQUIRE(enters == 3);
    }
}

TEST_CASE("Drag proposed action changes send a move without restarting")
{
    runtime host_runtime;
    scene view{400, 200};
    auto area = add_area(view, 0, 100);
    auto tile = view.content_item()->add<item>();
    auto& data = tile->attached<drag>();
    int enters{}, exits{}, moves{};
    drop_action last_proposal{};
    area->entered += [&](drag_event&) { ++enters; };
    area->exited += [&] { ++exits; };
    area->position_changed += [&](drag_event& event) {
        ++moves;
        last_proposal = event.proposed_action;
    };
    data.start();
    data.proposed_action = drop_action::copy;
    REQUIRE(enters == 1);
    REQUIRE(exits == 0);
    REQUIRE(moves == 1);
    REQUIRE(last_proposal == drop_action::copy);
    REQUIRE(area->contains_drag);
}

TEST_CASE("Drag retains the successful drop target until another sequence")
{
    runtime host_runtime;
    scene view{400, 200};
    auto area = add_area(view, 0, 100);
    auto tile = view.content_item()->add<item>();
    bool reject{};
    area->dropped += [&](drag_event& event) {
        event.accept(drop_action::copy);
        event.accepted = !reject;
    };
    auto& data = tile->attached<drag>();
    data.start();
    REQUIRE(data.drop() == drop_action::copy);
    REQUIRE_FALSE(data.active);
    REQUIRE(data.target == item_ptr{area});
    REQUIRE_FALSE(area->contains_drag);
    tile->x = 200;
    REQUIRE(data.target == item_ptr{area});
    data.start();
    REQUIRE_FALSE(*data.target);
    data.cancel();
    REQUIRE_FALSE(*data.target);

    tile->x = 0;
    reject = true;
    data.start();
    REQUIRE(data.drop() == drop_action::ignore);
    REQUIRE_FALSE(*data.target);
    data.start();
    data.cancel();
    REQUIRE_FALSE(*data.target);
    REQUIRE_FALSE(area->contains_drag);
}

TEST_CASE("Drag retains its completed target without owning it")
{
    runtime host_runtime;
    scene view{400, 200};
    auto area = make_ptr<drop_area>();
    view.content_item()->add(area);
    area->width = area->height = 100;
    area->dropped += [](drag_event& event) { event.accept(drop_action::copy); };
    auto tile = view.content_item()->add<item>();
    auto& data = tile->attached<drag>();
    data.start();
    REQUIRE(data.drop() == drop_action::copy);
    REQUIRE(data.target == item_ptr{area});
    area = nullptr;
    REQUIRE_FALSE(*data.target);
    REQUIRE_FALSE(data.active);
}
