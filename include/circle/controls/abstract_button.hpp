#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

#include <string>

namespace circle {

class timer;

class CIRCLE_API abstract_button : public control
{
public: /*properties*/
    property<std::string> text;
    property<bool> checkable{false};
    property<bool> checked{false};

public: /*signals*/
    signal<> clicked;
    signal<> toggled;
    signal<> released;
    signal<> canceled;
    signal<> press_and_hold;

public:
    abstract_button();
    ~abstract_button() override;

protected:
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    virtual bool next_check_state() const;
    void activate();

private:
    void start_hold_timer();
    void stop_hold_timer();
    ptr<timer> hold_timer_;
    bool held_{};
};

} // namespace circle
