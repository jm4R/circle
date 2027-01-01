#include <circle/accessibility.hpp>
#include <circle/controls/detail/spin_box_control.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>
#include <include/core/SkRRect.h>

#include <algorithm>
#include <cmath>

namespace circle::detail {

namespace {

constexpr unit button_column_width = 22;
constexpr unit focus_width = 2;

// One half of the column at the right edge, inside the frame of the box.
class spin_button final : public button
{
public:
    enum direction_t
    {
        up,
        down
    };

    explicit spin_button(direction_t direction) : direction_{direction} {}

protected:
    void draw(gfx::context ctx) override
    {
        if (!ctx.canvas)
        {
            return;
        }
        const auto palette = resolved_theme();
        const auto paint_with = [&](color value) {
            SkPaint paint;
            paint.setAntiAlias(true);
            paint.setColor(sk_color(value, ctx.opacity));
            return paint;
        };
        if (*enabled && (*pressed || *hovered))
        {
            // Only the outer corner follows the frame.
            const float radius =
                std::max(0.0f, palette.corner_radius - palette.border_width);
            SkVector corners[4]{};
            corners[direction_ == up ? SkRRect::kUpperRight_Corner
                                     : SkRRect::kLowerRight_Corner] = {radius,
                                                                       radius};
            SkRRect shape;
            // The frame is thicker while the box has the focus.
            const float covered = parent() && *parent()->active_focus
                                      ? focus_width - palette.border_width
                                      : 0.0f;
            shape.setRectRadii(
                SkRect::MakeLTRB(0, direction_ == up ? covered : 0.0f,
                                 *width - covered,
                                 *height - (direction_ == up ? 0.0f : covered)),
                corners);
            ctx.canvas->drawRRect(
                shape, paint_with(*pressed ? palette.surface_pressed
                                           : palette.surface_hovered));
        }

        const float x = *width * 0.5f;
        const float y = *height * 0.5f;
        const float reach = std::clamp(*height * 0.22f, 2.0f, 4.0f);
        const float tip = direction_ == up ? -reach / 2 : reach / 2;
        SkPathBuilder arrow;
        arrow.moveTo(x - reach, y - tip);
        arrow.lineTo(x, y + tip);
        arrow.lineTo(x + reach, y - tip);
        auto paint = paint_with(*enabled ? palette.foreground
                                         : palette.foreground_disabled);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(1.5f);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        ctx.canvas->drawPath(arrow.detach(), paint);
    }

private:
    direction_t direction_;
};

// The text, drawn inside the frame of the box.
class spin_editor final : public text_field
{
public:
    spin_editor() { narrow_right_padding(); }

protected:
    void draw(gfx::context ctx) override { text_input::draw(ctx); }

    void on_theme_changed() override
    {
        text_field::on_theme_changed();
        narrow_right_padding();
    }

private:
    // Leaves more room for the text of a narrow box.
    void narrow_right_padding()
    {
        right_padding = resolved_theme().item_spacing / 2;
    }
};

} // namespace

spin_box_control::spin_box_control()
{
    set_focus_scope(true);
    focus_policy = circle::focus_policy::strong_focus;
    cursor_shape = circle::cursor_shape::arrow_cursor;
    editor_ = add_internal<spin_editor>();
    increase_button_ = add_internal<spin_button>(spin_button::up);
    decrease_button_ = add_internal<spin_button>(spin_button::down);
    editor_->active_focus_on_tab = false;
    increase_button_->focus_policy = circle::focus_policy::no_focus;
    decrease_button_->focus_policy = circle::focus_policy::no_focus;
    editor_->focus = true;

    // Like QQuickSpinBox, a held indicator repeats after a delay and the
    // release steps only when no repeat has started.
    part_connections_.reserve(8);
    for (const bool increase : {true, false})
    {
        auto& indicator = increase ? increase_button_ : decrease_button_;
        part_connections_.emplace_back(
            indicator->pressed.value_changed().connect(
                [this, increase](bool down) {
                    if (down)
                    {
                        start_press_repeat(increase);
                    }
                    else
                    {
                        press_repeat_ = nullptr;
                    }
                }));
        part_connections_.emplace_back(
            indicator->clicked.connect([this, increase] {
                if (!press_repeated_)
                {
                    step(increase, true);
                }
            }));
    }
    part_connections_.emplace_back(
        editor_->editing_finished.connect([this] { commit_editor(); }));
    part_connections_.emplace_back(
        editor_->content_width.value_changed().connect(
            [this] { update_implicit_size(); }));
    part_connections_.emplace_back(
        editor_->implicit_height.value_changed().connect(
            [this] { update_implicit_size(); }));
    // Like QQuickSpinBox, losing focus commits even intermediate text.
    part_connections_.emplace_back(
        editor_->active_focus.value_changed().connect([this](bool focused) {
            if (!focused && *editable)
            {
                commit_editor();
            }
        }));
    editable.value_changed().connect([this] { refresh_children(); });
    wrap.value_changed().connect([this] { refresh_children(); });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });
    editor_->baseline_offset.value_changed().connect(
        [this](unit value) { style_baseline_.apply(value); });
    style_baseline_.apply(*editor_->baseline_offset);
    key_pressed.connect_own([this](key_event& ev) {
        if (!*enabled)
        {
            return;
        }
        if (ev.key == key_code::up)
        {
            step(true, true);
            ev.accepted = true;
        }
        else if (ev.key == key_code::down)
        {
            step(false, true);
            ev.accepted = true;
        }
        else if (*editable && (ev.key == key_code::return_key ||
                               ev.key == key_code::return2 ||
                               ev.key == key_code::keypad_enter))
        {
            // The editor lets Return through; like QQuickSpinBox, the spin
            // box then commits even intermediate text.
            commit_editor();
        }
    });

    update_implicit_size();
    relayout();
}

void spin_box_control::start_press_repeat(bool increase)
{
    press_repeated_ = false;
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    if (!owner)
    {
        return;
    }
    press_repeat_ = make_ptr<timer>(*owner);
    press_repeat_->interval = 300;
    press_repeat_->triggered += [this, increase] {
        if (!press_repeated_)
        {
            press_repeated_ = true;
            press_repeat_->interval = 100;
            press_repeat_->repeat = true;
            press_repeat_->restart();
            return;
        }
        step(increase, true);
    };
    press_repeat_->start();
}

void spin_box_control::increase()
{
    step(true, false);
}

void spin_box_control::decrease()
{
    step(false, false);
}

void spin_box_control::update_step_controls(bool can_decrease,
                                            bool can_increase)
{
    editor_->read_only = !*editable;
    increase_button_->enabled = *wrap || can_increase;
    decrease_button_->enabled = *wrap || can_decrease;
}

void spin_box_control::relayout()
{
    const unit border = resolved_theme().border_width;
    const unit column =
        std::clamp(std::floor(*width / 3), unit{0}, button_column_width);
    const unit half = std::max(unit{0}, *height / 2 - border);
    editor_->width = std::max(unit{0}, *width - column - border);
    editor_->height = *height;
    for (const auto& part : {increase_button_, decrease_button_})
    {
        part->x = *width - column - border;
        part->width = std::max(unit{0}, column);
        part->height = half;
    }
    increase_button_->y = border;
    decrease_button_->y = border + half;
}

void spin_box_control::on_event(event& ev)
{
    control::on_event(ev);
    if (!*enabled || ev.type != event_type::wheel || !wheel_enabled)
    {
        return;
    }
    const float delta = ev.wheel.pixel_delta.y != 0 ? ev.wheel.pixel_delta.y
                                                    : ev.wheel.angle_delta.y;
    if (delta > 0)
    {
        step(true, true);
        ev.wheel.accepted = true;
    }
    else if (delta < 0)
    {
        step(false, true);
        ev.wheel.accepted = true;
    }
}

void spin_box_control::update_implicit_size()
{
    const auto palette = resolved_theme();
    // Publish height first: changing width can synchronously relayout the
    // editor and report a newer height while the font is changing.
    implicit_height = std::max(palette.control_height,
                               editor_ ? *editor_->implicit_height : unit{0});
    const unit text_width = editor_ ? *editor_->content_width : unit{0};
    implicit_width =
        std::max(unit{120}, text_width + *editor_->left_padding +
                                *editor_->right_padding + button_column_width +
                                palette.border_width);
}

void spin_box_control::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool focused = *enabled && *active_focus;
    fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                      palette.surface);
    fill_rounded_rect(ctx, *increase_button_->x - palette.border_width, 0,
                      palette.border_width, *height, 0, palette.border);
    stroke_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                        focused ? focus_width : palette.border_width,
                        focused ? palette.focus : palette.border);
}

void spin_box_control::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}

void spin_box_control::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::spin_box;
    description.value = *editor_->text;
    description.actions |=
        accessible_action::increase | accessible_action::decrease;
    if (editable)
    {
        description.states |= accessible_state::editable;
    }
}

bool spin_box_control::perform_accessibility_action(accessible_action action)
{
    if (action == accessible_action::increase)
    {
        step(true, true);
        return true;
    }
    if (action == accessible_action::decrease)
    {
        step(false, true);
        return true;
    }
    return control::perform_accessibility_action(action);
}

} // namespace circle::detail
