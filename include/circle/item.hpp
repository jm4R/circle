#pragma once

#include <circle/export.hpp>

#include <circle/anchors.hpp>
#include <circle/cursor.hpp>
#include <circle/detail/axis_bounds.hpp>
#include <circle/diagnostics.hpp>
#include <circle/item_layer.hpp>
#include <circle/layout.hpp>
#include <circle/object.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/utils/gfx.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

class SkMatrix;

namespace circle {

class item;
class pointer_handler;
using item_ptr = tracking_ptr<item>;
struct accessible_description;
struct accessible_node;
enum class accessible_action : std::uint32_t;

namespace detail {
class drag_session;
// The visibility set on the item itself, which decides about geometry like in
// Qt Quick: a hidden row keeps its size. item::visible includes the ancestors.
bool explicitly_visible(const item& value);
} // namespace detail

class CIRCLE_API attached_object
{
public:
    virtual ~attached_object() = default;
};

namespace detail {

template <typename T>
ptr<T> make_child_object(item& parent)
{
    if constexpr (std::is_constructible_v<T, item&>)
    {
        return make_ptr<T>(parent);
    }
    else
    {
        return make_ptr<T>();
    }
}

// Tells an object that is not an item, such as a popup, where it belongs.
template <typename T>
void set_object_parent(const tracking_ptr<T>& child, item& parent);

// Key signal with QML Keys semantics (BeforeItem priority): connected
// handlers run first, and the item's own handling (connect_own) runs only for
// events they leave unaccepted.
class CIRCLE_API key_signal : public signal<key_event&>
{
public:
    key_signal();
    ~key_signal();
    key_signal(const key_signal&) = delete;
    key_signal& operator=(const key_signal&) = delete;

    void emit(key_event& ev);
    void operator()(key_event& ev) { emit(ev); }

    template <typename F>
    connection connect_own(F&& f) const
    {
        return own_.connect(std::forward<F>(f));
    }

private:
    signal<key_event&> own_;
    std::shared_ptr<bool> alive_;
};

} // namespace detail

class CIRCLE_API item : public object
{
public:
    enum transform_origin_t
    {
        top_left,
        top,
        top_right,
        left,
        center,
        right,
        bottom_left,
        bottom,
        bottom_right
    };

private:
    struct parent_connections
    {
        scoped_connection destroyed;
        scoped_connection x, y, width, height, visible;
        // What the parent currently counts in its children bounds.
        std::optional<detail::child_span> horizontal, vertical;
        // explicitly_visible() as last reported by child_visibility_changed.
        bool shown;
    };

    item_ptr parent_;
    std::optional<parent_connections> parent_connections_;

public: /*properties*/
    property<unit> x;
    property<unit> y;
    property<unit> width;
    property<unit> height;
    property<unit> implicit_width{0};
    property<unit> implicit_height{0};
    // Distance from the top to the baseline of the item's text, used by
    // baseline anchors and align_baseline.
    property<unit> baseline_offset{0};
    property<float> scale{1.0f};
    property<float> rotation{0.0f};
    property<float> opacity{1.0f};
    property<transform_origin_t> transform_origin{center};
    property<unit> z{0};
    property<bool> visible{true};
    // Reads false while an ancestor is disabled. The value assigned meanwhile
    // applies once they are enabled again.
    property<bool> enabled{true};
    property<bool> clip{false};
    // Requested focus inside the enclosing focus scope; active_focus reports
    // whether keyboard input is actually delivered to this item or to an
    // item inside this focus scope.
    property<bool> focus;
    readonly_property<bool, item> active_focus{false};
    property<bool> active_focus_on_tab{false};
    // Shown while the pointer is over the item.
    property<circle::cursor_shape> cursor_shape{
        circle::cursor_shape::arrow_cursor};
    readonly_property<rect, item> children_rect;
    readonly_property<unit, item> children_width{0};
    readonly_property<unit, item> children_height{0};
    circle::anchors anchors;
    circle::item_layer layer;

public: /*signals*/
    detail::key_signal key_pressed;
    detail::key_signal key_released;
    signal<> visual_changed;

    // Fired when a child is added, inserted or destroyed. A destroyed
    // child may still occupy a null slot in children() at this point.
    signal<> children_changed;
    signal<> child_geometry_changed; // child x/y/width/height changed
    // The visibility set on a child itself changed.
    signal<> child_visibility_changed;

public:
    item();
    ~item() override;
    void force_active_focus(
        circle::focus_reason reason = circle::focus_reason::other);

    bool is_focus_scope() const { return focus_scope_; }
    // The item holding requested focus inside this focus scope (or inside
    // this top-level item of a detached tree).
    item_ptr scoped_focus_item() const { return scoped_focus_; }
    // The next (or previous) visible, enabled item with active_focus_on_tab in
    // tree order, wrapping inside the nearest tab fence (an open popup) or the
    // whole tree. Returns this item when no other candidate exists.
    item_ptr next_item_in_focus_chain(bool forward = true);

    const item_ptr& parent() const noexcept { return parent_; }
    // The item whose children() receive what add() and insert() get: this one,
    // or the content of a control that keeps its children there.
    virtual item& child_host() { return *this; }
    void add(item_ptr child);
    virtual void insert(item_ptr child, std::size_t index);
    // Inserts after sibling, or at the end if sibling is not a child. A child
    // of this item moves there.
    virtual void insert_after(const item_ptr& sibling, item_ptr child);
    // True for a repeater, which takes no place among the content of a
    // container itself, but creates items that do.
    virtual bool creates_siblings() const { return false; }
    virtual circle::scene* scene();
    virtual const circle::scene* scene() const;
    // The SDL window hosting this item's scene, if any.
    circle::window* window();
    const circle::window* window() const;

    // Changes the theme for this item and the items inside it, but not for the
    // popups they open. The function gets the theme of the parent, so it can
    // change single values and the rest still follows the scene. An empty
    // function removes the change.
    void adjust_theme(std::function<void(theme&)> adjust);
    // The theme of the scene with the changes made for this item.
    theme resolved_theme() const;

    circle::layout_attached& layout();
    const circle::layout_attached& layout() const;

    template <typename T>
    T& attached()
    {
        static_assert(std::is_base_of_v<attached_object, T>,
                      "Attached types derive from attached_object");
        const std::type_index type{typeid(T)};
        for (const auto& [key, value] : attached_objects_)
        {
            if (key == type)
            {
                return static_cast<T&>(*value);
            }
        }
        std::unique_ptr<attached_object> created;
        if constexpr (std::is_constructible_v<T, item&>)
        {
            created = std::make_unique<T>(*this);
        }
        else
        {
            created = std::make_unique<T>();
        }
        auto& result = static_cast<T&>(*created);
        attached_objects_.emplace_back(type, std::move(created));
        return result;
    }

    // The attached object of type T if one was already created.
    template <typename T>
    T* find_attached() const
    {
        const std::type_index type{typeid(T)};
        for (const auto& [key, value] : attached_objects_)
        {
            if (key == type)
            {
                return static_cast<T*>(value.get());
            }
        }
        return nullptr;
    }

    // Default accessibility semantics; controls extend the base description
    // (focusability, focus and enabled state).
    virtual void
        describe_accessibility(accessible_description& description) const;
    // Appends the nodes of the children. A view overrides it to arrange them.
    virtual void
        collect_accessible_children(std::vector<accessible_node>& nodes) const;
    // Performs an action other than set_focus; returns whether it applied.
    virtual bool perform_accessibility_action(accessible_action action);
    // The same for something that the item draws itself, by the part of its
    // accessible_node.
    virtual bool perform_part_accessibility_action(int part,
                                                   accessible_action action);
    // The same for an action that an item inside this one did not perform.
    virtual bool perform_child_accessibility_action(item& child,
                                                    accessible_action action);

    // Alt+key mnemonic of the item, normalized by case like Qt's
    // QKeySequence::mnemonic, or 0.
    virtual std::uint32_t mnemonic_key() const { return 0; }
    // Like Qt's ShortcutOverride: true when the focused item handles this key
    // itself, so window shortcuts do not take it.
    virtual bool overrides_shortcut(const key_event& ev) const;
    // Called when the scene routes the item's unique mnemonic to it.
    virtual void activate_mnemonic() {}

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
            static_assert(std::is_base_of_v<object, T>,
                          "Only objects can be children");
            item& host = child_host();
            auto created = detail::make_child_object<T>(host);
            tracking_ptr<T> result = created;
            host.owning_objects_.emplace_back(std::move(created));
            detail::set_object_parent(result, host);
            object_added(result);
            return result;
        }
    }

    const std::vector<item_ptr>& children() const noexcept { return children_; }

    virtual void render(gfx::context& ctx);
    virtual gfx::texture texture(gfx::context ctx);
    virtual bool is_texture_provider() const;
    std::uint64_t visual_revision() const { return visual_revision_; }
    std::uint64_t content_revision() const { return content_revision_; }

    // Local capture omits the root's transform, visibility and opacity.
    void render_source(gfx::context ctx);
    void ref_hidden_source();
    void deref_hidden_source();

    // Runs pending polish() now instead of before the next render. Called
    // automatically by render() and find_mouse_target().
    void ensure_polished();

    // Polishes children-first, so a parent deriving its size from them (a
    // positioner) sees their final size in the same pass.
    void polish_tree();

    bool contains_point(float abs_x, float abs_y) const;
    virtual bool is_mouse_target() const;
    item* find_mouse_target(float abs_x, float abs_y);

    // Maps a point from scene space into this item's local
    // (0,0..width,height) space, accounting for every ancestor's
    // translation, rotation, and scale. Used by items that need actual local
    // coordinates (e.g. click position), not just a hit-test boolean.
    std::pair<float, float> map_to_local(float scene_x, float scene_y) const;

    // Maps a local point into logical scene coordinates. This is the inverse
    // of map_to_local(), including transformed and scrolled ancestors. Target
    // pixels are these coordinates times the target's device pixel ratio.
    std::pair<float, float> map_to_scene(float local_x, float local_y) const;

protected:
    // Applies x/y and the visual transform around transform_origin. Callers
    // must pair this with canvas->save()/restore().
    void apply_transform(gfx::context& ctx) const;

    // Maps a point from this item's own local space into the space its
    // children's x/y are defined in. Identity for a plain item; flickable
    // overrides this to add its content_x/content_y scroll offset.
    virtual std::pair<float, float> to_children_space(float local_x,
                                                      float local_y) const;

    // Inverse of to_children_space(), used while mapping a descendant back
    // into scene coordinates.
    virtual std::pair<float, float> from_children_space(float child_x,
                                                        float child_y) const;

    // Lets specialized items opt into a non-local anchor coordinate space.
    // Ordinary items remain restricted to their parent and siblings.
    virtual bool accepts_external_anchor_target(const item& target) const;

    virtual void draw(gfx::context ctx);
    virtual void render_content(gfx::context ctx);
    bool has_negative_z_children();
    void render_children(gfx::context ctx, bool negative_z);
    virtual void invalidate();

    virtual void polish() {}

    // Propagated after entering a scene and when its theme changes.
    virtual void on_theme_changed() {}

    // Scene-space cursor rectangle for the host IME while this item edits
    // text with focus.
    virtual std::optional<rect> input_method_area() const { return {}; }
    // Full input-method state of an editing item; nothing otherwise.
    virtual std::optional<input_method_state> input_method_query() const
    {
        return {};
    }

    virtual bool is_hover_target() const { return is_mouse_target(); }
    virtual void on_hover(bool /*inside*/) {}

    // Clears transient hover/press state when this item leaves a scene while
    // participating in that scene's pointer routing.
    virtual void cancel_pointer_state() {}

    // Requests polish() before the next render. Deferring matters when
    // reacting to a child being destroyed: before_destroyed fires while the
    // child is still non-null in children(), so acting immediately would
    // touch an object that is about to disappear.
    void set_polish_needed();

    void redraw();
    void redraw_presentation();

protected:
    property<circle::focus_reason> focus_reason_{circle::focus_reason::other};

    void set_focus_scope(bool enabled) { focus_scope_ = enabled; }
    // Keeps Tab/Shift+Tab traversal that starts inside this item inside it.
    void set_tab_fence(bool enabled) { tab_fence_ = enabled; }
    void set_blocks_child_pointer_input(bool blocks)
    {
        blocks_child_pointer_input_ = blocks;
        redraw_presentation();
    }

    template <typename... Properties>
    void redraw_on(const Properties&... properties)
    {
        auto on_change = [this] {
            invalidate();
            redraw();
        };
        auto f = [&](const auto& p) { p.value_changed() += on_change; };
        (f(properties), ...);
    }

protected:
    // Takes an item made by add<T>().
    virtual void own_child(ptr<item> child);
    // Called for an object other than an item made by add<T>().
    virtual void object_added(const tracking_ptr<object>& /*value*/) {}

    // Insert among the children of this item itself, whatever its child_host().
    void insert_child(item_ptr child, std::size_t index = last_child);
    void insert_child_after(const item_ptr& sibling, item_ptr child);
    static constexpr std::size_t last_child = static_cast<std::size_t>(-1);

    // A component part keeps its original owner even if reparented visually.
    template <typename T, typename... Args>
        requires std::is_base_of_v<item, T>
    tracking_ptr<T> add_internal(Args&&... args)
    {
        auto child = make_ptr<T>(std::forward<Args>(args)...);
        static_cast<item&>(*child).ownership_ = child_ownership::internal;
        return add_owned_item(std::move(child));
    }

    // Keep ownership independent of the visual tree, with teardown in ~item().
    template <typename T>
        requires std::is_base_of_v<item, T>
    tracking_ptr<T> retain_item(ptr<T> child)
    {
        tracking_ptr<T> result = child;
        static_cast<item&>(*child).ownership_ = child_ownership::retained;
        owning_items_.emplace_back(std::move(child));
        return result;
    }

    ptr<item> take_retained_item(const item_ptr& child);

    // Detaches a visually attached child with independent ownership.
    bool detach_child(item_ptr child);
    // Gives the places the listed children have in children() to them in the
    // listed order.
    void order_children(const std::vector<item_ptr>& order);
    void cleanup_children();
    // Children in stacking order: stable by z, otherwise declaration order.
    const std::vector<item*>& paint_order();

private:
    template <typename T>
    tracking_ptr<T> add_owned_item(ptr<T> child)
    {
        tracking_ptr<T> result = child;
        owning_items_.emplace_back(std::move(child));
        insert_child(result);
        return result;
    }

    void set_active_focus_state(bool active) { active_focus.set(active); }
    void notify_scene_left();

    friend class anchors;
    friend class positioner;
    friend class item_layer;
    friend class pointer_handler;
    friend class popup;
    friend class scene;
    friend class item_view_base;
    friend class table_view_base;
    friend class mouse_area;
    friend class detail::drag_session;
    friend class accessible;
    void request_semantic_update();
    std::uint64_t visual_revision_{1};
    std::uint64_t content_revision_{1};
    unsigned hidden_source_refs_{};
    item_ptr positioner_cull_parent_;
    bool notifying_visual_{};
    enum class child_ownership : unsigned char
    {
        ordinary,
        internal,
        retained
    };
    child_ownership ownership_{child_ownership::ordinary};
    mutable std::unique_ptr<circle::layout_attached> layout_;
    std::unique_ptr<std::function<void(theme&)>> theme_adjustment_;
    std::vector<ptr<item>> owning_items_;
    std::vector<item_ptr> children_;
    std::vector<item*> paint_order_;
    std::vector<tracking_ptr<pointer_handler>> pointer_handlers_;
    std::vector<ptr<object>> owning_objects_;
    // This item entered or left a scene, or the scene's theme changed.
    signal<> scene_updated_;
    detail::axis_bounds horizontal_bounds_;
    detail::axis_bounds vertical_bounds_;
    bool children_dirty_{false};
    bool paint_order_dirty_{true};
    bool polish_needed_{false};
    bool focus_scope_{false};
    bool tab_fence_{false};
    bool blocks_child_pointer_input_{false};
    circle::focus_reason requested_focus_reason_{circle::focus_reason::other};
    item_ptr scoped_focus_;
    std::vector<std::pair<std::type_index, std::unique_ptr<attached_object>>>
        attached_objects_;

    SkMatrix transform_matrix() const;
    std::pair<float, float> origin_offset() const;
    std::pair<float, float> to_local(float parent_x, float parent_y) const;
    void collect_items_at(float parent_x, float parent_y,
                          std::vector<item_ptr>& found,
                          bool pointer_order = false);
    bool contains_local(float local_x, float local_y) const;
    void register_pointer_handler(pointer_handler* handler);
    void unregister_pointer_handler(pointer_handler* handler);
    void collect_pointer_handlers(
        float parent_x, float parent_y,
        std::vector<tracking_ptr<pointer_handler>>& handlers);
    using span_slot = std::optional<detail::child_span> parent_connections::*;
    void update_horizontal_bounds(item& child);
    void update_vertical_bounds(item& child);
    void forget_child_bounds(item& child);
    void replace_child_span(detail::axis_bounds& bounds, item& child,
                            span_slot slot,
                            std::optional<detail::child_span> next);
    void publish_children_rect();
    void notify_theme_changed();
    void on_child_visibility_changed(item& child);
    void resume_active_focus();
    // A value the ancestors turned off, remembering the item's own one.
    struct turned_off
    {
        bool assigned;
        interceptor_handle<bool> writes;
    };
    // A bool property that also reads false below an ancestor where it does.
    struct inherited_flag
    {
        property<bool> item::*value;
        std::unique_ptr<turned_off> item::*state;
        const char* conflict;
    };
    static const inherited_flag enabled_flag;
    static const inherited_flag visible_flag;
    void pass_to_children(const inherited_flag& flag);
    void inherit(const inherited_flag& flag, bool parent_value);
    std::unique_ptr<turned_off> disabled_;
    std::unique_ptr<turned_off> hidden_;
    friend bool detail::explicitly_visible(const item& value);
    void on_focus_requested(bool requested);
    item* enclosing_focus_scope();
    item* deepest_scoped_focus();
    bool focus_scope_receives_input() const;
    void release_scoped_focus();
    void adopt_requested_focus();
    void yield_active_focus();
    void polish_subtree();
    // Lays this item out now, without the rest of the scene, so that a view
    // knows its size.
    void polish_now();
    bool has_pending_polish() const;
};

inline bool detail::explicitly_visible(const item& value)
{
    return value.hidden_ ? value.hidden_->assigned : *value.visible;
}

template <typename T>
void detail::set_object_parent(const tracking_ptr<T>& child, item& parent)
{
    if constexpr (requires { child->set_parent(item::tracking_from(&parent)); })
    {
        child->set_parent(item::tracking_from(&parent));
    }
}

} // namespace circle
