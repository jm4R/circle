#pragma once

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/text_edit.hpp>

#include <string>

namespace circle {

class text_field : public control
{
public: /*properties*/
    property<std::string> text;
    property<std::string> placeholder_text;
    property<bool> read_only{false};

public: /*signals*/
    signal<> editing_finished;

public:
    text_field();

    tracking_ptr<text_edit> editor() const { return editor_; }

protected:
    void draw(gfx::context ctx) override;
    void on_event(const event& ev) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void layout_editor();
    void apply_theme();

    tracking_ptr<text_edit> editor_;
    bool syncing_{};
};

} // namespace circle
