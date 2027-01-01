#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/controls/detail/theme_follower.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/transition.hpp>

#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace circle {

class flickable;
class popup;
class popup_backdrop;

namespace detail {
// The popup whose panel is or contains the item, if any.
CIRCLE_API popup* popup_of(const item* candidate);
// Gives the popup a content item that scrolls when the popup is too low.
tracking_ptr<flickable> make_scrolled_content(popup& owner);
} // namespace detail

// As in QML, a popup can only be centered in its parent or in the overlay.
class CIRCLE_API popup_anchors
{
public:
    explicit popup_anchors(popup& owner) : owner_{owner} {}
    popup_anchors(const popup_anchors&) = delete;
    popup_anchors& operator=(const popup_anchors&) = delete;

    void center_in(item_ptr target);
    void clear() { center_in({}); }
    const item_ptr& center_target() const { return target_; }

private:
    popup& owner_;
    item_ptr target_;
};

// Like QQuickPopup, a popup is not an item: it stays with its parent item, and
// a panel with the background and the content is shown in the scene's overlay.
class CIRCLE_API popup : public object
{
private:
    // Declared first: the geometry and presentation properties are its own.
    ptr<item> frame_;
    ptr<control> panel_;

public: /*properties*/
    enum close_policy_flag : unsigned
    {
        no_auto_close = 0,
        close_on_press_outside = 1,
        close_on_press_outside_parent = 2,
        close_on_release_outside = 4,
        close_on_release_outside_parent = 8,
        close_on_escape = 16
    };

public:
    // Relative to the parent. Assigning requests a position; reading returns
    // the effective one, which margins and centering can change.
    property<unit>& x;
    property<unit>& y;
    property<unit>& width;
    property<unit>& height;
    property<unit>& implicit_width;
    property<unit>& implicit_height;
    property<float>& opacity;
    property<float>& scale;
    property<item::transform_origin_t>& transform_origin;
    property<unit>& z;
    property<bool>& visible;
    property<bool>& enabled;
    property<bool>& clip;
    const property_view<bool> active_focus;

    // A margin of at least zero keeps that edge inside the window and lets an
    // implicit size shrink to fit; edges default to margins.
    property<unit> margins{-1};
    property<std::optional<unit>> left_margin;
    property<std::optional<unit>> top_margin;
    property<std::optional<unit>> right_margin;
    property<std::optional<unit>> bottom_margin;
    // Space around content_item; follows the theme until assigned.
    property<unit> padding;
    property<std::optional<unit>> left_padding;
    property<std::optional<unit>> top_padding;
    property<std::optional<unit>> right_padding;
    property<std::optional<unit>> bottom_padding;
    readonly_property<unit, popup> available_width{0};
    readonly_property<unit, popup> available_height{0};

    readonly_property<bool, popup> opened{false};
    property<bool> modal{false};
    property<bool> dim{false};
    property<unsigned> close_policy{close_on_escape | close_on_press_outside};
    property<tracking_ptr<transition>> enter;
    property<tracking_ptr<transition>> exit;
    // Whether opening the popup moves active focus to it.
    property<bool> focus{false};
    // Holds the children. A single child of the default item provides the
    // content size; with no or several children it is zero.
    property<item_ptr> content_item;
    popup_anchors anchors{*this};

public: /*signals*/
    detail::key_signal& key_pressed;
    detail::key_signal& key_released;
    signal<> closed;
    signal<> about_to_show;
    signal<> about_to_hide;

public:
    popup();
    ~popup() override;

    const item_ptr& parent() const noexcept { return parent_; }
    // add<T>() on an item sets the parent; ownership is independent of it.
    void set_parent(item_ptr value);
    circle::scene* scene() const;

    // As item::adjust_theme(). A popup starts from the theme of the scene, not
    // of its parent.
    void adjust_theme(std::function<void(theme&)> adjust);
    theme resolved_theme() const;

    // Children belong to content_item.
    using child_container = popup;
    template <typename T>
    tracking_ptr<T> add()
    {
        if constexpr (std::is_base_of_v<item, T>)
        {
            auto created = make_ptr<T>();
            tracking_ptr<T> result = created;
            own_child(std::move(created));
            return result;
        }
        else
        {
            auto result = child_host().template add<T>();
            object_added(result);
            return result;
        }
    }
    virtual void add(item_ptr child);
    virtual void insert_after(const item_ptr& sibling, item_ptr child);
    item& child_host() const;

    template <typename T>
    T& attached()
    {
        return panel_->template attached<T>();
    }

    virtual void
        describe_accessibility(accessible_description& description) const;

    void open();
    void close();
    // Opens at a point of the scene, whatever the parent.
    void open_at(float scene_x, float scene_y);
    void open_below(const item& anchor, unit gap = 2);

    void force_active_focus(
        circle::focus_reason reason = circle::focus_reason::other);
    bool contains_point(float scene_x, float scene_y) const;
    std::pair<float, float> map_to_scene(float local_x, float local_y) const;
    std::pair<float, float> map_to_local(float scene_x, float scene_y) const;

protected:
    // As in item.
    virtual void own_child(ptr<item> child);
    virtual void object_added(const tracking_ptr<object>& /*value*/) {}

    // Paints the panel behind the content.
    virtual void draw(gfx::context ctx);
    virtual void update_implicit_size();
    // Places the content inside the panel.
    virtual void arrange();
    virtual void on_theme_changed();
    virtual bool accepts_pointer() const { return true; }
    virtual void on_panel_event(event&) {}
    virtual void set_visible(bool value);
    // Closing through close_policy (Escape or an outside press/release).
    virtual void dismiss();
    virtual void dismiss_on_escape();
    virtual bool outside_parent(point position) const;
    // Computes the panel's position and limits its implicit size.
    virtual void place(circle::scene& owner);
    virtual void configure_backdrop(item& backdrop, circle::scene& owner);
    virtual color backdrop_color() const;
    virtual std::shared_ptr<transition_playback>
        play_visibility_transition(bool entering,
                                   std::function<void()> finished);

    void redraw();
    void redraw_backdrop();
    void reposition();
    // Puts the panel at a point of the scene and publishes x and y.
    void set_scene_position(point position);
    // The same for a popup whose x and y are scene coordinates.
    void set_overlay_position(point position);
    // Limits an implicit height, for a popup that places itself.
    void limit_height(unit value) { height_limit_ = value; }
    // The assigned x and y, before margins and centering.
    point requested_position() const { return requested_position_; }
    void set_cursor(cursor_shape value);
    // item::order_children() for the children of child_host().
    void order_content(const std::vector<item_ptr>& order);
    // Owns a part until the popup's handles have expired.
    template <typename T>
    tracking_ptr<T> retain_part(ptr<T> part)
    {
        tracking_ptr<T> result = part;
        parts_.emplace_back(std::move(part));
        return result;
    }
    void attach_part(const item_ptr& part);
    void detach_part(const item_ptr& part);
    bool is_part(const item_ptr& part) const;
    std::pair<unit, unit> content_size() const;
    unit padding_of(const property<std::optional<unit>>& edge) const;
    // Fits an implicit size to the window even without margins, like a QML
    // Dialog.
    void set_always_fits(bool value) { always_fits_ = value; }

private:
    friend tracking_ptr<flickable> detail::make_scrolled_content(popup& owner);
    friend class popup_anchors;
    friend class popup_backdrop;
    friend class popup_panel;

    void update_scene();
    void leave_overlay();
    void raise();
    void show_popup();
    void hide_popup();
    void finish_animation();
    void finish_enter();
    void finish_exit();
    void run_transition(bool entering);
    void replace_content();
    void observe_content();
    void parent_moved();
    const item* single_content_child() const;

    static constexpr float unlimited = std::numeric_limits<float>::max();
    property<unit> width_limit_{unlimited};
    property<unit> height_limit_{unlimited};
    ptr<popup_backdrop> backdrop_;
    ptr<item> default_content_;
    std::vector<ptr<item>> parts_;
    item_ptr parent_;
    item_ptr current_content_;
    item_ptr previous_focus_;
    point requested_position_{};
    std::pair<point, point> parent_corners_{};
    detail::theme_follower<unit> themed_padding_;
    std::shared_ptr<transition_playback> playback_;
    bool always_fits_{};
    bool positioning_{}, reposition_again_{};
    bool entering_{}, closing_{};
    bool animating_{};
    // The requested and the effective position when a transition started.
    std::pair<point, point> animated_from_{};
    std::uint64_t transition_generation_{};
    interceptor_handle<bool> visibility_;
    std::vector<scoped_connection> content_connections_;
    std::vector<scoped_connection> scene_connections_;
    scoped_connection parent_scene_changed_;
    scoped_connection parent_destroyed_;
};

} // namespace circle
