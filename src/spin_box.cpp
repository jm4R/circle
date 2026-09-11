#include <circle/spin_box.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkPaint.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace circle {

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
            return;

        const auto palette = resolved_theme();
        const auto ink = effectively_enabled() ? palette.foreground
                                                : palette.foreground_disabled;
        const float center_x = static_cast<float>(*width) * 0.5f;
        const float center_y = static_cast<float>(*height) * 0.5f;
        const float extent = std::max(
            3.0f, std::min(static_cast<float>(*width),
                           static_cast<float>(*height)) * 0.14f);

        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeWidth(std::max(
            1.5f, static_cast<float>(palette.border_width) * 1.5f));
        ctx.canvas->drawLine(center_x - extent, center_y,
                             center_x + extent, center_y, paint);
        if (symbol_ == plus)
            ctx.canvas->drawLine(center_x, center_y - extent,
                                 center_x, center_y + extent, paint);
    }

private:
    symbol_t symbol_;
};

} // namespace

spin_box::spin_box()
    : editor_owner_{make_ptr<text_field>()},
      increase_owner_{make_ptr<spin_button>(spin_button::plus)},
      decrease_owner_{make_ptr<spin_button>(spin_button::minus)}
{
    cursor = "default";
    editor_ = editor_owner_;
    increase_button_ = increase_owner_;
    decrease_button_ = decrease_owner_;
    add(item::tracking_from(editor_.get()));
    add(item::tracking_from(increase_button_.get()));
    add(item::tracking_from(decrease_button_.get()));

    increase_button_->clicked.connect([this] { increase(); });
    decrease_button_->clicked.connect([this] { decrease(); });
    editor_->editing_finished.connect([this] { commit_editor(); });

    auto range_changed = [this] {
        normalize_value();
        update_children();
    };
    from.value_changed().connect(range_changed);
    to.value_changed().connect(range_changed);
    step_size.value_changed().connect([this] { update_children(); });
    value.value_changed().connect([this] {
        if (!updating_)
            normalize_value();
        update_text();
        update_children();
    });
    decimals.value_changed().connect([this] {
        normalize_value();
        update_text();
    });
    editable.value_changed().connect([this] { update_children(); });
    wrap.value_changed().connect([this] { update_children(); });
    enabled.value_changed().connect([this] { update_children(); });
    width.value_changed().connect([this] { relayout(); });
    height.value_changed().connect([this] { relayout(); });
    key_pressed.connect([this](key_event& ev) {
        if (!effectively_enabled())
            return;
        if (ev.key == SDLK_UP)
        {
            increase();
            ev.accepted = true;
        }
        else if (ev.key == SDLK_DOWN)
        {
            decrease();
            ev.accepted = true;
        }
    });

    update_implicit_size();
    normalize_value();
    update_text();
    update_children();
    relayout();
}

void spin_box::increase()
{
    set_user_value(*value + std::abs(*step_size));
}

void spin_box::decrease()
{
    set_user_value(*value - std::abs(*step_size));
}

void spin_box::set_user_value(double candidate)
{
    const double lower = std::min(*from, *to);
    const double upper = std::max(*from, *to);
    if (wrap)
    {
        if (candidate > upper)
            candidate = lower;
        else if (candidate < lower)
            candidate = upper;
    }
    candidate = std::clamp(candidate, lower, upper);
    const int precision = std::clamp(*decimals, 0, 12);
    const double factor = std::pow(10.0, precision);
    candidate = std::round(candidate * factor) / factor;
    if (candidate == *value)
        return;
    updating_ = true;
    value = candidate;
    updating_ = false;
    value_modified(candidate);
}

void spin_box::normalize_value()
{
    if (updating_)
        return;
    const double lower = std::min(*from, *to);
    const double upper = std::max(*from, *to);
    const int precision = std::clamp(*decimals, 0, 12);
    const double factor = std::pow(10.0, precision);
    const double normalized =
        std::round(std::clamp(*value, lower, upper) * factor) / factor;
    if (normalized != *value)
    {
        updating_ = true;
        value = normalized;
        updating_ = false;
    }
}

void spin_box::commit_editor()
{
    try
    {
        std::size_t consumed = 0;
        const double parsed = std::stod(*editor_->value, &consumed);
        if (consumed == editor_->value->size() && std::isfinite(parsed))
        {
            set_user_value(parsed);
            update_text();
            return;
        }
    }
    catch (...)
    {
    }
    update_text();
}

void spin_box::update_text()
{
    if (!editor_)
        return;
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(std::clamp(*decimals, 0, 12))
           << *value;
    editor_->value = stream.str();
}

void spin_box::update_children()
{
    if (!editor_)
        return;
    const bool active = *enabled;
    const double lower = std::min(*from, *to);
    const double upper = std::max(*from, *to);
    editor_->enabled = active;
    editor_->read_only = !*editable;
    increase_button_->enabled = active && (*wrap || *value < upper);
    decrease_button_->enabled = active && (*wrap || *value > lower);
}

void spin_box::relayout()
{
    if (!editor_)
        return;
    const auto palette = resolved_theme();
    const unit gap = std::max(unit{2}, palette.item_spacing / 2);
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

void spin_box::on_event(const event& ev)
{
    control::on_event(ev);
    if (!effectively_enabled() || ev.type != event_type::sdl ||
        ev.sdl->type != SDL_EVENT_MOUSE_WHEEL)
        return;
    if (ev.sdl->wheel.y > 0)
        increase();
    else if (ev.sdl->wheel.y < 0)
        decrease();
}

void spin_box::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = 180;
    implicit_height = palette.control_height;
}

void spin_box::on_theme_changed()
{
    control::on_theme_changed();
    relayout();
}

} // namespace circle
