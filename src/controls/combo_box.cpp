#include <circle/accessibility.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/scene.hpp>
#include <circle/utils/utf8.hpp>

#include "private/control_paint.hpp"
#include "private/popup_panel.hpp"
#include "private/text_shaping.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <utility>

namespace circle {

// The rows of an open list, scrolled by its popup.
class combo_popup_rows : public item
{
public:
    explicit combo_popup_rows(combo_box& owner) : owner_{owner} {}
    using item::redraw;

    bool is_mouse_target() const override { return *owner_.enabled; }

    void describe_accessibility(
        accessible_description& description) const override
    {
        item::describe_accessibility(description);
        description.role = accessible_role::list;
        description.states |= accessible_state::selectable;
        description.row_count = *owner_.count;
    }
    void collect_accessible_children(
        std::vector<accessible_node>& nodes) const override
    {
        owner_.collect_accessible_rows(nodes);
    }
    bool perform_part_accessibility_action(int part,
                                           accessible_action action) override
    {
        if (action != accessible_action::press || part >= *owner_.count)
        {
            return false;
        }
        owner_.select_item(part);
        return true;
    }

protected:
    void draw(gfx::context ctx) override { owner_.draw_popup_rows(ctx); }

    void on_event(event& ev) override
    {
        if (ev.type != event_type::pointer)
        {
            return;
        }
        auto& pointer = ev.pointer;
        if (pointer.type == pointer_event_type::press)
        {
            pointer.accepted = true;
        }
        else if (pointer.type == pointer_event_type::move)
        {
            owner_.set_highlight(
                owner_.popup_index_at(pointer.position.x, pointer.position.y),
                true);
        }
        else if (pointer.type == pointer_event_type::release &&
                 pointer.button == mouse_button::left)
        {
            owner_.select_item(
                owner_.popup_index_at(pointer.position.x, pointer.position.y));
        }
    }

private:
    combo_box& owner_;
};

class combo_popup_target : public popup
{
public:
    explicit combo_popup_target(combo_box& owner) : owner_{owner}
    {
        rows_ = retain_part(make_ptr<combo_popup_rows>(owner));
        view_ = detail::make_scrolled_content(*this);
        padding = 0;
        top_margin = 6;
        bottom_margin = 6;
        close_policy = close_on_escape | close_on_press_outside_parent;
        view_->add(rows_);
        rows_->width = BIND_EQ(view_->width);
        view_->content_height = BIND_EQ(rows_->height);
        follow_owner_theme();
    }

    void follow_owner_theme()
    {
        adjust_theme([this](theme& value) { value = owner_.resolved_theme(); });
    }

    // The list inside is all there is to describe.
    void describe_accessibility(accessible_description&) const override {}

    combo_popup_rows& rows() { return *rows_; }
    flickable& view() { return *view_; }
    void update_rows()
    {
        update_implicit_size();
        reposition();
        rows_->redraw();
    }

    void show_row(int index, unit row_height)
    {
        if (index >= 0)
        {
            detail::scroll_into_view(*view_, index * row_height, row_height);
        }
    }

    void watch_owner_visibility()
    {
        owner_hidden_.disconnect();
        if (!owner_.popup_open)
        {
            return;
        }
        // The overlay has no visibility relationship to the opener's tree.
        if (!owner_.visible)
        {
            owner_.popup_open.set_current_value(false);
            return;
        }
        owner_hidden_ =
            owner_.visible.value_changed().connect([this](bool shown) {
                if (!shown)
                {
                    owner_.popup_open.set_current_value(false);
                }
            });
    }

protected:
    bool accepts_pointer() const override { return visible && *owner_.enabled; }

    void update_implicit_size() override
    {
        implicit_width = *owner_.width;
        implicit_height = rows_ ? *rows_->height : unit{0};
        arrange();
    }

    // Below the control, or above it when only that side has enough room.
    void place(circle::scene& scene) override
    {
        constexpr unit gap = 2;
        const unit low = top_margin->value_or(0);
        const unit high = *scene.height - bottom_margin->value_or(0);
        limit_height(std::max(unit{0}, high - low));
        const auto [left, top] = owner_.map_to_scene(0, 0);
        const auto [below_x, below] =
            owner_.map_to_scene(0, *owner_.height + gap);
        const unit above = top - gap - *height;
        const unit wanted =
            below + *height > high && above >= low ? above : unit{below};
        set_scene_position(
            {left, std::clamp(wanted, low, std::max(low, high - *height))});
    }

    void draw(gfx::context ctx) override
    {
        const auto palette = resolved_theme();
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                                  palette.corner_radius, palette.surface);
        detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                    palette.corner_radius, palette.border_width,
                                    palette.border);
    }

private:
    combo_box& owner_;
    tracking_ptr<flickable> view_;
    tracking_ptr<combo_popup_rows> rows_;
    scoped_connection owner_hidden_;
};

// The text of an editable box, drawn inside the frame of the box.
class combo_editor final : public text_field
{
public:
    explicit combo_editor(combo_box& owner) : owner_{&owner}
    {
        active_focus_on_tab = false;
        clear_vertical_padding();
        active_focus.value_changed() += [this](bool active) {
            if (!active && owner_)
            {
                owner_->leave_editor();
            }
        };
    }

    // The box is destroyed before its children.
    void forget_owner() { owner_ = nullptr; }

protected:
    void draw(gfx::context ctx) override { text_input::draw(ctx); }

    void before_user_insertion() override
    {
        inserted_ = true;
        text_field::before_user_insertion();
    }

    // A rejected insertion must not count as the next edit.
    bool handle_key_press(key_event& ev) override
    {
        inserted_ = false;
        return text_field::handle_key_press(ev);
    }

    void after_user_edit() override
    {
        const auto self = item::tracking_from(this);
        const bool inserted = std::exchange(inserted_, false);
        text_field::after_user_edit();
        if (self && owner_)
        {
            owner_->user_edited(inserted);
        }
    }

    void on_theme_changed() override
    {
        text_field::on_theme_changed();
        clear_vertical_padding();
    }

private:
    void clear_vertical_padding()
    {
        top_padding = bottom_padding = right_padding = 0;
    }

    combo_box* owner_;
    bool inserted_{};
};

namespace {

// Bytes of `text` whose letters match `prefix` in any case, or npos.
std::size_t matching_prefix(const std::string& text, const std::string& prefix)
{
    const auto next = [](const std::string& value, std::size_t& at) {
        auto result = utf8::decode_codepoint(value, at);
        at = utf8::next_codepoint(value, at);
        if (result >= 'a' && result <= 'z')
        {
            result -= 'a' - 'A';
        }
        return detail::upper_case(result);
    };
    std::size_t in_text{};
    std::size_t in_prefix{};
    while (in_prefix < prefix.size())
    {
        if (in_text >= text.size() ||
            next(text, in_text) != next(prefix, in_prefix))
        {
            return std::string::npos;
        }
    }
    return in_text;
}

} // namespace

combo_box::~combo_box()
{
    if (editor_)
    {
        editor_->forget_owner();
    }
}

combo_box::combo_box()
{
    focus_policy = circle::focus_policy::strong_focus;
    popup_target_ = make_ptr<combo_popup_target>(*this);
    popup_target_->z = 1000;
    popup_target_->set_parent(tracking_from(this));

    height.value_changed() += [this] { update_baseline(); };
    model.value_changed() += [this] {
        if (!installing_model_)
        {
            model_connections_.clear();
            texts_ = *model;
            select_first_row();
        }
    };
    // Like QQuickComboBox, an assigned index is kept as is: -1 or an index
    // past the end selects nothing until a model replacement.
    current_index.value_changed() += [this] {
        auto self = tracking_from(this);
        update_current_text();
        if (self && !accepting_)
        {
            edit_text.set_current_value(*current_text);
        }
        if (self)
        {
            redraw();
        }
    };
    editable.value_changed() += [this](bool value) { show_editor(value); };
    edit_text.value_changed() += [this](const std::string& value) {
        if (editor_ && *editor_->text != value)
        {
            editor_->text = value;
        }
    };
    popup_open.value_changed() += [this] {
        auto self = tracking_from(this);
        if (popup_target_)
        {
            auto target = static_pointer_cast<combo_popup_target>(
                tracking_ptr<popup>{popup_target_});
            target->watch_owner_visibility();
            if (!self || !target)
            {
                return;
            }
            if (popup_open && !texts_.empty())
            {
                target->open();
            }
            else
            {
                target->close();
            }
        }
        if (self)
        {
            redraw();
            set_highlight(*current_index, false);
        }
    };
    popup_opened_changed_ =
        popup_target_->opened.value_changed().connect([this](bool open) {
            if (!open && popup_open)
            {
                popup_open.set_current_value(false);
            }
        });
    width.value_changed() += [this] {
        layout_popup();
        layout_editor();
    };
    height.value_changed() += [this] {
        layout_popup();
        layout_editor();
    };
    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus || !*enabled)
        {
            return;
        }
        if (ev.key == key_code::escape && popup_open)
        {
            popup_open.set_current_value(false);
        }
        else if (editable && !popup_open &&
                 (ev.key == key_code::return_key ||
                  ev.key == key_code::return2 ||
                  ev.key == key_code::keypad_enter))
        {
            // Like a text field, it lets the key reach its parents.
            accept_edit();
            return;
        }
        else if (editable && ev.key != key_code::down &&
                 ev.key != key_code::up &&
                 !(popup_open && (ev.key == key_code::space ||
                                  ev.key == key_code::return_key ||
                                  ev.key == key_code::return2 ||
                                  ev.key == key_code::keypad_enter)))
        {
            // The editor handles the keys that search or move in the list of
            // a plain box.
            return;
        }
        else if (ev.key == key_code::space ||
                 (popup_open && (ev.key == key_code::return_key ||
                                 ev.key == key_code::return2 ||
                                 ev.key == key_code::keypad_enter)))
        {
            // Like QQuickComboBox, Return and Enter only accept an open popup.
            if (popup_open && *highlighted_index >= 0)
            {
                select_item(*highlighted_index);
            }
            else
            {
                toggle_popup();
            }
        }
        else if (ev.key == key_code::down || ev.key == key_code::up)
        {
            if (texts_.empty())
            {
                return;
            }
            const int direction = ev.key == key_code::down ? 1 : -1;
            if (popup_open)
            {
                // Like QQuickComboBox, an open popup without a highlighted
                // item highlights the first one on Down and ignores Up.
                const int next = *highlighted_index + direction;
                if (next >= 0 && next < *count)
                {
                    set_highlight(next, true);
                }
            }
            else
            {
                // Like QQuickComboBox, stepping past either end does nothing
                // and in particular does not emit activated again.
                const int next = *current_index + direction;
                if (next >= 0 && next < *count)
                {
                    select_item(next);
                }
            }
        }
        else if (ev.key == key_code::home || ev.key == key_code::end)
        {
            if (texts_.empty())
            {
                return;
            }
            move_to(ev.key == key_code::home ? 0 : *count - 1);
        }
        else if (const int found = next_item_starting_with(ev.key); found >= 0)
        {
            move_to(found);
        }
        else
        {
            return;
        }
        ev.accepted = true;
    });

    update_implicit_size();
    layout_popup();
}

void combo_box::set_model(std::nullptr_t)
{
    install_model({}, {});
}

void combo_box::install_model(std::vector<scoped_connection> connections,
                              std::vector<std::string> texts)
{
    auto self = tracking_from(this);
    installing_model_ = true;
    model = std::vector<std::string>{};
    if (!self)
    {
        return;
    }
    installing_model_ = false;
    model_connections_ = std::move(connections);
    texts_ = std::move(texts);
    select_first_row();
}

void combo_box::replace_rows(int first, int removed,
                             std::vector<std::string> added)
{
    const auto begin =
        texts_.erase(texts_.begin() + first, texts_.begin() + first + removed);
    texts_.insert(begin, std::make_move_iterator(added.begin()),
                  std::make_move_iterator(added.end()));
    auto self = tracking_from(this);
    if (texts_.empty() && *current_index >= 0)
    {
        current_index.set_current_value(-1);
    }
    if (self)
    {
        refresh_rows();
    }
}

void combo_box::select_first_row()
{
    auto self = tracking_from(this);
    // A new model selects its first item without activation.
    const int index = texts_.empty() ? -1 : 0;
    if (index != *current_index)
    {
        current_index.set_current_value(index);
    }
    if (self)
    {
        refresh_rows();
    }
}

void combo_box::refresh_rows()
{
    auto self = tracking_from(this);
    count.set(static_cast<int>(texts_.size()));
    if (!self)
    {
        return;
    }
    const auto previous = *current_text;
    update_current_text();
    if (self && *current_text != previous && !accepting_)
    {
        edit_text.set_current_value(*current_text);
    }
    if (!self)
    {
        return;
    }
    update_implicit_size();
    if (texts_.empty())
    {
        popup_open.set_current_value(false);
    }
    if (self)
    {
        layout_popup();
        redraw();
        set_highlight(*current_index, false);
    }
}

void combo_box::select_all()
{
    if (editor_ && editable)
    {
        editor_->select_all();
    }
}

float combo_box::text_end() const
{
    const auto palette = resolved_theme();
    return std::max(0.0f, *width - palette.horizontal_padding - 4 -
                              palette.item_spacing);
}

void combo_box::show_editor(bool shown)
{
    const bool focused = *active_focus;
    set_focus_scope(shown);
    if (shown && !editor_)
    {
        editor_ = add_internal<combo_editor>(*this);
        editor_->validator = BIND_EQ(validator);
        editor_->input_method_hints = BIND_EQ(input_method_hints);
        editor_->select_by_mouse = BIND_EQ(select_text_by_mouse);
        editor_->read_only = BIND_EQ(popup_open);
        acceptable_input.set(BIND_EQ(editor_->acceptable_input));
        editor_->text = *edit_text;
    }
    if (!editor_)
    {
        return;
    }
    editor_->visible = shown;
    editor_->focus = shown;
    layout_editor();
    if (focused)
    {
        force_active_focus();
    }
    redraw();
}

void combo_box::layout_editor()
{
    if (editor_)
    {
        editor_->width = text_end();
        editor_->height = *height;
        editor_->vertical_alignment = align_vcenter;
    }
}

void combo_box::user_edited(bool inserted)
{
    const auto typed = *editor_->text;
    if (inserted && !typed.empty() && !editor_->input_method_composing)
    {
        for (const auto& candidate : texts_)
        {
            const auto matched = matching_prefix(candidate, typed);
            if (matched == std::string::npos || matched == candidate.size())
            {
                if (matched == candidate.size())
                {
                    break;
                }
                continue;
            }
            // The typed letters keep their case, and typing on replaces the
            // selected rest.
            const auto completed = typed + candidate.substr(matched);
            // edit_text may have this value from the previous letter already.
            editor_->text = completed;
            editor_->select(utf8::utf16_length(completed),
                            utf8::utf16_length(typed));
            edit_text.set_current_value(completed);
            return;
        }
    }
    edit_text.set_current_value(typed);
}

int combo_box::find_ignoring_case(const std::string& text) const
{
    const auto found = std::ranges::find_if(texts_, [&](const auto& row) {
        return matching_prefix(row, text) == row.size();
    });
    return found == texts_.end() ? -1
                                 : static_cast<int>(found - texts_.begin());
}

void combo_box::accept_edit()
{
    if (!acceptable_input)
    {
        return;
    }
    const auto self = item::tracking_from(this);
    if (const int index = find_ignoring_case(*edit_text); index >= 0)
    {
        current_index.set_current_value(index);
        if (self)
        {
            edit_text.set_current_value(text_at(index));
        }
    }
    if (self)
    {
        accepted();
    }
    if (!self)
    {
        return;
    }
    // The text stays when no row has it.
    accepting_ = true;
    current_index.set_current_value(find_ignoring_case(*edit_text));
    if (self)
    {
        accepting_ = false;
        redraw();
    }
}

void combo_box::leave_editor()
{
    if (!editable || popup_open || !acceptable_input)
    {
        return;
    }
    const int index = find_ignoring_case(*edit_text);
    if (index < 0)
    {
        return;
    }
    const auto self = item::tracking_from(this);
    const bool changes = index != *current_index;
    current_index.set_current_value(index);
    if (self)
    {
        edit_text.set_current_value(text_at(index));
    }
    if (self && changes)
    {
        activated(index);
    }
}

int combo_box::find(const std::string& text) const
{
    const auto found = std::ranges::find(texts_, text);
    return found == texts_.end() ? -1
                                 : static_cast<int>(found - texts_.begin());
}

std::string combo_box::text_at(int index) const
{
    return index >= 0 && index < static_cast<int>(texts_.size())
               ? texts_[static_cast<std::size_t>(index)]
               : std::string{};
}

void combo_box::update_current_text()
{
    current_text.set(text_at(*current_index));
}

void combo_box::set_highlight(int index, bool interactive)
{
    if (!popup_open || index < 0 || index >= *count)
    {
        index = -1;
    }
    auto self = tracking_from(this);
    if (highlighted_index.set(index) && self && *highlighted_index == index)
    {
        redraw();
        auto& target = static_cast<combo_popup_target&>(*popup_target_);
        target.rows().redraw();
        target.show_row(index, resolved_theme().popup_item_height);
        if (interactive && index >= 0)
        {
            highlighted(index);
        }
    }
}

void combo_box::layout_popup()
{
    if (!popup_target_)
    {
        return;
    }
    const auto palette = resolved_theme();
    auto& target = static_cast<combo_popup_target&>(*popup_target_);
    target.width = *width;
    target.rows().height = *count * palette.popup_item_height;
    target.update_rows();
}

void combo_box::toggle_popup()
{
    if (texts_.empty())
    {
        return;
    }
    popup_open.set_current_value(!*popup_open);
}

void combo_box::move_to(int index)
{
    if (popup_open)
    {
        set_highlight(index, true);
    }
    else if (index != *current_index)
    {
        select_item(index);
    }
}

// Like QQuickComboBox's keyboard search: the next item after the current one
// whose text starts with the typed letter, wrapping around.
int combo_box::next_item_starting_with(key_code key) const
{
    const auto letter = static_cast<std::uint32_t>(key);
    if (!((letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9')))
    {
        return -1;
    }
    const int start = popup_open && *highlighted_index >= 0 ? *highlighted_index
                                                            : *current_index;
    for (int step = 1; step <= *count; ++step)
    {
        const int index = ((start + step) % *count + *count) % *count;
        const auto& value = texts_[static_cast<std::size_t>(index)];
        if (!value.empty() &&
            static_cast<std::uint32_t>(std::tolower(
                static_cast<unsigned char>(value.front()))) == letter)
        {
            return index;
        }
    }
    return -1;
}

void combo_box::select_item(int index)
{
    if (index < 0 || index >= *count)
    {
        return;
    }
    auto self = tracking_from(this);
    current_index.set_current_value(index);
    if (self)
    {
        popup_open.set_current_value(false);
    }
    if (self)
    {
        activated(index);
    }
}

int combo_box::popup_index_at(float scene_x, float scene_y) const
{
    const auto local = static_cast<combo_popup_target&>(*popup_target_)
                           .rows()
                           .map_to_local(scene_x, scene_y);
    const float row_height = resolved_theme().popup_item_height;
    if (local.first < 0 || local.first >= *popup_target_->width ||
        local.second < 0 || local.second >= *count * row_height ||
        row_height <= 0)
    {
        return -1;
    }
    return std::clamp(static_cast<int>(local.second / row_height), 0,
                      *count - 1);
}

void combo_box::update_implicit_size()
{
    const auto palette = resolved_theme();
    unit widest = 0;
    for (const auto& entry : texts_)
    {
        widest = std::max(widest, detail::measure_text_width(entry, palette));
    }
    implicit_width =
        std::max(unit{120}, widest + palette.horizontal_padding * 2 + 18);
    implicit_height = palette.control_height;
}

void combo_box::update_baseline()
{
    style_baseline_.apply(detail::centered_text_baseline(
        *current_text, resolved_theme(), 0, *height));
}

void combo_box::on_theme_changed()
{
    control::on_theme_changed();
    update_baseline();
    if (popup_target_)
    {
        static_cast<combo_popup_target&>(*popup_target_).follow_owner_theme();
    }
    layout_popup();
    if (popup_open && popup_target_)
    {
        static_pointer_cast<combo_popup_target>(
            tracking_ptr<popup>{popup_target_})
            ->watch_owner_visibility();
    }
}

void combo_box::on_event(event& ev)
{
    const bool was_pressed = *pressed;
    control::on_event(ev);
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::release &&
        ev.pointer.button == mouse_button::left && was_pressed &&
        contains_point(ev.pointer.position.x, ev.pointer.position.y))
    {
        toggle_popup();
    }
}

void combo_box::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = *enabled;
    const bool focused = active && (visual_focus || (editable && active_focus));
    const color fill = editable  ? palette.surface
                       : pressed ? palette.surface_pressed
                       : hovered ? palette.surface_hovered
                                 : palette.surface;
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                              fill);
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius,
                                focused ? 2 : palette.border_width,
                                focused ? palette.focus : palette.border);
    // Like the text field content item of Qt's ComboBox, the text is clipped
    // before the indicator instead of running past the control.
    const float indicator_left = *width - palette.horizontal_padding - 4;
    if (ctx.canvas)
    {
        ctx.canvas->save();
        ctx.canvas->clipRect(SkRect::MakeLTRB(
            0, 0, std::max(0.0f, indicator_left - palette.item_spacing),
            *height));
    }
    // Like its non-scrolling text field, right-to-left text ends before the
    // indicator and is clipped at the start of the control when too wide.
    const color ink = active ? palette.foreground : palette.foreground_disabled;
    if (editable)
    {
        // The editor draws its text.
    }
    else if (detail::is_right_to_left(*current_text))
    {
        detail::draw_right_text(ctx, *current_text, ink, palette,
                                indicator_left - palette.item_spacing, 0,
                                *height);
    }
    else
    {
        detail::draw_left_text(ctx, *current_text, ink, palette,
                               palette.horizontal_padding, 0, *height);
    }
    if (ctx.canvas)
    {
        ctx.canvas->restore();
    }

    if (ctx.canvas)
    {
        const float cx = *width - palette.horizontal_padding;
        const float cy = *height * 0.5f;
        SkPathBuilder path;
        if (popup_open)
        {
            path.moveTo(cx - 4, cy + 2);
            path.lineTo(cx, cy - 2);
            path.lineTo(cx + 4, cy + 2);
        }
        else
        {
            path.moveTo(cx - 4, cy - 2);
            path.lineTo(cx, cy + 2);
            path.lineTo(cx + 4, cy - 2);
        }
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(1.5f);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        const auto ink =
            active ? palette.foreground : palette.foreground_disabled;
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        ctx.canvas->drawPath(path.detach(), paint);
    }
}

void combo_box::draw_popup_rows(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const float row_height = palette.popup_item_height;
    for (int i = 0; i < *count; ++i)
    {
        const float y = i * row_height;
        if (i == *highlighted_index)
        {
            detail::fill_rounded_rect(ctx, 1, y + 1, *popup_target_->width - 2,
                                      row_height - 2, palette.corner_radius,
                                      palette.surface_hovered);
        }
        else if (i == *current_index)
        {
            detail::fill_rounded_rect(ctx, 1, y + 1, *popup_target_->width - 2,
                                      row_height - 2, palette.corner_radius,
                                      palette.selection);
        }
        if (ctx.canvas)
        {
            ctx.canvas->save();
            ctx.canvas->clipRect(
                SkRect::MakeLTRB(0, y,
                                 std::max(0.0f, *popup_target_->width -
                                                    palette.horizontal_padding),
                                 y + row_height));
        }
        detail::draw_elided_text(
            ctx, texts_[static_cast<std::size_t>(i)], palette.foreground,
            palette, palette.horizontal_padding, y,
            *popup_target_->width - palette.horizontal_padding * 2, row_height,
            0);
        if (ctx.canvas)
        {
            ctx.canvas->restore();
        }
    }
}

void combo_box::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::combo_box;
    description.value = editable ? *edit_text : *current_text;
    if (editable)
    {
        description.states |= accessible_state::editable;
    }
    description.actions |=
        accessible_action::press | accessible_action::show_menu;
    description.states |= accessible_state::expandable;
    if (popup_open)
    {
        description.states |= accessible_state::expanded;
    }
}

// Only the rows in view, as a model can be long.
void combo_box::collect_accessible_rows(
    std::vector<accessible_node>& nodes) const
{
    auto& target = static_cast<combo_popup_target&>(*popup_target_);
    const auto& view = target.view();
    const float row_height = resolved_theme().popup_item_height;
    if (row_height <= 0)
    {
        return;
    }
    const int first =
        std::max(0, static_cast<int>(*view.content_y / row_height));
    const int last =
        std::min(*count, static_cast<int>(std::ceil(
                             (*view.content_y + *view.height) / row_height)));
    for (int index = first; index < last; ++index)
    {
        accessible_node row;
        row.role = accessible_role::list_item;
        row.name = text_at(index);
        row.row = index;
        row.source = item::tracking_from(static_cast<item*>(&target.rows()));
        row.part = index;
        const auto [x, y] = target.rows().map_to_scene(0, index * row_height);
        row.bounds = {x, y, *target.rows().width, row_height};
        row.actions = accessible_action::press;
        row.states = accessible_state::selectable;
        if (index == *current_index)
        {
            row.states |= accessible_state::selected;
        }
        if (index == *highlighted_index && active_focus)
        {
            row.states |= accessible_state::focused;
        }
        nodes.push_back(std::move(row));
    }
}

bool combo_box::perform_accessibility_action(accessible_action action)
{
    if (action == accessible_action::press ||
        action == accessible_action::show_menu)
    {
        popup_open.set_current_value(!*popup_open);
        return true;
    }
    return control::perform_accessibility_action(action);
}

} // namespace circle
