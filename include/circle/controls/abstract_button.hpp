#pragma once

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

#include <string>

namespace circle {

class abstract_button : public control
{
public: /*properties*/
    property<std::string> text;
    property<bool> checkable{false};
    property<bool> checked{false};

public: /*signals*/
    signal<> clicked;
    signal<> toggled;

public:
    abstract_button();

protected:
    void on_event(const event& ev) override;
    virtual bool next_check_state() const;
    void activate();
};

} // namespace circle
