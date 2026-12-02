#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <typeinfo>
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

// An in-process value carried by an internal drag without serializing it.
class drag_payload
{
public:
    drag_payload() = default;

    template <typename T>
    static drag_payload make(T value)
    {
        drag_payload result;
        result.value_ = std::make_shared<const T>(std::move(value));
        result.type_ = &typeid(T);
        return result;
    }

    // The value if it holds a T, otherwise null.
    template <typename T>
    const T* get() const
    {
        return value_ && *type_ == typeid(T)
                   ? static_cast<const T*>(value_.get())
                   : nullptr;
    }

    explicit operator bool() const { return value_ != nullptr; }
    bool operator==(const drag_payload& other) const
    {
        return value_ == other.value_;
    }

private:
    std::shared_ptr<const void> value_;
    const std::type_info* type_{};
};

// What a host needs to run an operating-system drag (drag_type automatic).
struct platform_drag_request
{
    mime_data_map mime_data;
    drop_action supported_actions{};
    drop_action proposed_action{};
    // Scene coordinates of the hot spot when the drag started.
    point position;
};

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
    drag_payload payload;

    bool has_text() const;
    std::string text() const;
    bool has_html() const;
    std::string html() const;
    bool has_urls() const;
    std::vector<std::string> urls() const;
    std::string get_data_as_string(const std::string& format) const;
    // The raw bytes of a format, for binary MIME payloads.
    std::vector<std::byte> get_data(const std::string& format) const;

    void accept();
    void accept(drop_action value);
    void accept_proposed_action();
};

// QML attached Drag: item.attached<drag>().
class CIRCLE_API drag : public attached_object
{
public:
    // QML Drag.dragType: none (activation drives the drag), automatic (the
    // host may run an operating-system drag; otherwise internal) or internal.
    enum drag_type_t
    {
        none,
        automatic,
        internal
    };

public: /*properties*/
    property<bool> active{false};
    property<item_ptr> source;
    property<point> hot_spot;
    property<std::vector<std::string>> keys;
    property<mime_data_map> mime_data;
    property<drop_action> supported_actions{
        drop_action::copy | drop_action::move | drop_action::link};
    property<drop_action> proposed_action{drop_action::move};
    property<drag_type_t> drag_type{none};
    // Delivered to drop areas of the same process with the MIME data.
    property<drag_payload> payload;

    const read_only_property<item_ptr> target{target_};

public: /*signals*/
    // QML Drag.dragFinished: the action of a finished drop or system drag.
    signal<drop_action> drag_finished;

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
