#pragma once

#include <circle/controls/control.hpp>
#include <circle/controls/tab_button.hpp>

#include <vector>

namespace circle {

class tab_bar : public control
{
public: /*properties*/
    property<int> current_index{-1};
    property<unit> spacing{0};

public: /*signals*/
    signal<int> activated;

public:
    tab_bar();

    tracking_ptr<tab_button> add_tab(std::string text);
    int count() const { return static_cast<int>(tabs_.size()); }
    tracking_ptr<tab_button> tab_at(int index) const;
    bool is_mouse_target() const override { return false; }

protected:
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void repair_index();
    void synchronize_tabs();
    void relayout();
    void move_current(int direction);

    std::vector<tracking_ptr<tab_button>> tabs_;
    bool repairing_{};
};

} // namespace circle
