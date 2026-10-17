#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace circle {

namespace detail {
class drag_session;
}

enum class drop_action : std::uint32_t
{
    ignore = 0x0u,
    copy = 0x1u,
    move = 0x2u,
    link = 0x4u,
};

constexpr drop_action operator|(drop_action lhs, drop_action rhs) noexcept
{
    return static_cast<drop_action>(static_cast<std::uint32_t>(lhs) |
                                    static_cast<std::uint32_t>(rhs));
}

constexpr drop_action operator&(drop_action lhs, drop_action rhs) noexcept
{
    return static_cast<drop_action>(static_cast<std::uint32_t>(lhs) &
                                    static_cast<std::uint32_t>(rhs));
}

constexpr drop_action& operator|=(drop_action& lhs, drop_action rhs) noexcept
{
    return lhs = lhs | rhs;
}

using mime_data_map = std::map<std::string, std::string>;

// QML DragEvent, in the coordinates of the receiving drop_area.
struct CIRCLE_API drag_event
{
    unit x{};
    unit y{};
    item_ptr source;
    std::vector<std::string> keys;
    std::vector<std::string> formats;
    drop_action supported_actions{};
    drop_action proposed_action{};
    drop_action action{};
    bool accepted{};
    mime_data_map mime_data;

    bool has_text() const;
    std::string text() const;
    bool has_html() const;
    std::string html() const;
    bool has_urls() const;
    std::vector<std::string> urls() const;
    std::string get_data_as_string(const std::string& format) const;

    void accept();
    void accept(drop_action value);
    void accept_proposed_action();
};

// QML attached Drag: item.attached<drag>().
class CIRCLE_API drag : public attached_object
{
public: /*properties*/
    property<bool> active{false};
    property<item_ptr> source;
    property<point> hot_spot;
    property<std::vector<std::string>> keys;
    property<mime_data_map> mime_data;
    property<drop_action> supported_actions{
        drop_action::copy | drop_action::move | drop_action::link};
    property<drop_action> proposed_action{drop_action::move};

    const read_only_property<item_ptr> target{target_};

public:
    explicit drag(item& attachee);
    ~drag() override;

    void start();
    void start(drop_action supported);
    void cancel();
    drop_action drop();

private:
    void on_active_changed();
    void update();
    drag_event make_event() const;
    point hot_spot_in_scene() const;

    item& attachee_;
    property<item_ptr> target_;
    std::unique_ptr<detail::drag_session> session_;
    std::vector<scoped_connection> connections_;
    bool dropping_{};
};

} // namespace circle
