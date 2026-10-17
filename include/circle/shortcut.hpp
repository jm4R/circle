#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <string>
#include <vector>

namespace circle {

class CIRCLE_API shortcut : public object
{
public:
    enum class shortcut_context
    {
        window_shortcut,
        application_shortcut
    };

private:
    property<std::string> native_text_;
    property<std::string> portable_text_;

public: /*properties*/
    property<bool> auto_repeat{true};
    property<shortcut_context> context{shortcut_context::window_shortcut};
    property<bool> enabled{true};
    property<std::string> sequence;
    property<std::vector<std::string>> sequences;

    const read_only_property<std::string> native_text{native_text_};
    const read_only_property<std::string> portable_text{portable_text_};

public: /*signals*/
    signal<> activated;
    signal<> activated_ambiguously;

public:
    // A window_shortcut fires only for key events routed through owner.
    explicit shortcut(circle::scene& owner);
    ~shortcut() override;

private:
    bool matches(const circle::scene& event_scene,
                 const key_event& event) const;
    void update_text();

    circle::scene* owner_{};
    circle::runtime* runtime_{};

    friend class runtime;
};

} // namespace circle
