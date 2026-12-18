#include <circle/accessibility.hpp>
#include <circle/controls/detail/spin_box_control.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkPaint.h>

#include <algorithm>

namespace circle::detail {

namespace {

class spin_button final : public button
{
public:
    enum symbol_t
    {
        plus,
        minus
    };

    explicit spin_button(symbol_t symbol) : symbol_{symbol} {}

protected:
    void draw(gfx::context ctx) override
    {
        button::draw(ctx);
        if (!ctx.canvas)
        {
            return;
        }

        const auto palette = resolved_theme();
        const auto ink = effectively_enabled() ? palette.foreground
                                               : palette.foreground_disabled;
        const float center_x = static_cast<float>(*width) * 0.5f;
        const float center_y = static_cast<float>(*height) * 0.5f;
        const float extent =
            std::max(3.0f, std::min(static_cast<float>(*width),
                                    static_cast<float>(*height)) *
                               0.14f);

        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeWidth(
            std::max(1.5f, static_cast<float>(palette.border_width) * 1.5f));
        ctx.canvas->drawLine(center_x - extent, center_y, center_x + extent,
                             center_y, paint);
        if (symbol_ == plus)
        {
            ctx.canvas->drawLine(center_x, center_y - extent, center_x,
                                 center_y + extent, paint);
        }
    }

private:
    symbol_t symbol_;
};

// Like the TextInput contentItem of a Qt Quick SpinBox: centered text and no
// horizontal padding of its own, so narrow spin boxes still show their value.
class spin_editor final : public text_field
{
public:
    spin_editor()
    {
        horizontal_alignment = align_hcenter;
        clear_horizontal_padding();
    }

protected:
    void on_theme_changed() override
    {
        text_field::on_theme_changed();
        clear_horizontal_padding();
    }

private:
    void clear_horizontal_padding()
    {
        left_padding = 0;
        right_padding = 0;
    }
};

unit indicator_gap(const theme& palette)
{
    return std::max(unit{2}, palette.item_spacing / 2);
}

} // namespace

spin_box_control::spin_box_control()
{
    set_focus_scope(true);
    focus_policy = circle::focus_policy::strong_focus;
    cursor = "default";
    editor_ = add_internal<spin_editor>();
    increase_button_ = add_internal<spin_button>(spin_button::plus);
    decrease_button_ = add_internal<spin_button>(spin_button::minus);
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
    enabled.value_changed().connect([this] { refresh_children(); });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });
    key_pressed.connect_own([this](key_event& ev) {
        if (!effectively_enabled())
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
    const bool active = *enabled;
    editor_->enabled = active;
    editor_->read_only = !*editable;
    increase_button_->enabled = active && (*wrap || can_increase);
    decrease_button_->enabled = active && (*wrap || can_decrease);
}

void spin_box_control::relayout()
{
    const auto palette = resolved_theme();
    const unit gap = indicator_gap(palette);
    const unit available_width = std::max(unit{0}, *width - gap * 2);
    const unit button_width = std::min(*height, available_width / 3);
    const unit editor_width =
        std::max(unit{0}, available_width - button_width * 2);

    decrease_button_->x = 0;
    decrease_button_->y = 0;
    decrease_button_->width = button_width;
    decrease_button_->height = *height;
    editor_->x = button_width + gap;
    editor_->y = 0;
    editor_->width = editor_width;
    editor_->height = *height;
    increase_button_->x = button_width + gap + editor_width + gap;
    increase_button_->y = 0;
    increase_button_->width = button_width;
    increase_button_->height = *height;
}

void spin_box_control::on_event(event& ev)
{
    control::on_event(ev);
    if (!effectively_enabled() || ev.type != event_type::wheel ||
        !wheel_enabled)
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
    implicit_width = std::max(unit{180}, text_width + *implicit_height * 2 +
                                             indicator_gap(palette) * 2);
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
