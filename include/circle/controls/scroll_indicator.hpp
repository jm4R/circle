#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {
class flickable;
class timer;

class CIRCLE_API scroll_indicator : public control
{
public:
    enum class orientation_t
    {
        horizontal,
        vertical
    };

private:
    property<bool> horizontal_{false};
    property<bool> vertical_{true};
    property<float> visual_position_{0.0f};
    property<float> visual_size_{0.0f};

public: /*properties*/
    property<bool> active{false};
    property<orientation_t> orientation{orientation_t::vertical};
    property<float> position{0.0f};
    property<float> size{0.0f};
    property<float> minimum_size{0.0f};

    const read_only_property<bool> horizontal{horizontal_};
    const read_only_property<bool> vertical{vertical_};
    const read_only_property<float> visual_position{visual_position_};
    const read_only_property<float> visual_size{visual_size_};

public:
    scroll_indicator();

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;

private:
    void update_metrics();
};

class CIRCLE_API scroll_indicator_attached : public attached_object
{
public:
    property<tracking_ptr<scroll_indicator>> horizontal;
    property<tracking_ptr<scroll_indicator>> vertical;
    explicit scroll_indicator_attached(item& owner);
    ~scroll_indicator_attached() override;

private:
    void attach(tracking_ptr<scroll_indicator>& previous,
                tracking_ptr<scroll_indicator> next, bool horizontal);
    void moved(bool horizontal);
    tracking_ptr<flickable> owner_;
    tracking_ptr<scroll_indicator> horizontal_;
    tracking_ptr<scroll_indicator> vertical_;
    scoped_connection x_changed_;
    scoped_connection y_changed_;
    scoped_connection movement_ended_;
    ptr<timer> activity_timer_;
};

} // namespace circle
