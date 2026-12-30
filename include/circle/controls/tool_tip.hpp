#pragma once

#include <circle/export.hpp>

#include <circle/controls/popup.hpp>
#include <circle/text.hpp>

#include <utility>

namespace circle {

class timer;

class CIRCLE_API tool_tip : public popup
{
public: /*properties*/
    property<std::string> text;
    property<int> delay{0};
    property<int> timeout{-1};

public:
    tool_tip();
    ~tool_tip() override;

    void describe_accessibility(
        accessible_description& description) const override;

    void show(std::string value, int duration = -1);
    void show_at(std::string value, float window_x, float window_y);
    void show_below(std::string value, const item& anchor, unit gap = 6);
    void hide();

protected:
    bool accepts_pointer() const override { return false; }
    void on_theme_changed() override;
    void update_implicit_size() override;
    void arrange() override;
    void set_visible(bool value) override;

private:
    friend class tool_tip_attached;
    void reposition_below(const item& anchor, unit gap = 6);
    std::pair<float, float> attached_position(const item& anchor) const;
    void show_attached(std::string value, const item& anchor);
    void reposition_attached(const item& anchor);
    void ensure_timers();
    void schedule_show();
    void show_pending();

    tracking_ptr<text_item> label_;
    ptr<timer> show_timer_;
    ptr<timer> hide_timer_;
    float pending_x_{};
    float pending_y_{};
};

class CIRCLE_API tool_tip_attached : public attached_object
{
public:
    property<std::string> text;
    property<int> delay{0};
    property<int> timeout{-1};
    property<bool> visible{false};
    explicit tool_tip_attached(item& owner);
    ~tool_tip_attached() override;
    void show(std::string value, int duration = -1);
    void hide();

private:
    void update();
    item_ptr owner_;
    tracking_ptr<circle::tool_tip> shared_;
    scoped_connection shared_visibility_;
    scoped_connection owner_changed_;
    scoped_connection visibility_changed_;
    interceptor_handle<bool> visibility_;
    bool requested_visible_{};
};

} // namespace circle
