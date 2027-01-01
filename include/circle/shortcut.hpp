#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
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

public: /*properties*/
    property<bool> auto_repeat{true};
    property<shortcut_context> context{shortcut_context::window_shortcut};
    property<bool> enabled{true};
    property<std::string> sequence;
    property<std::vector<std::string>> sequences;

    readonly_property<std::string, shortcut> native_text;
    readonly_property<std::string, shortcut> portable_text;

public: /*signals*/
    signal<> activated;
    signal<> activated_ambiguously;

public:
    // A window_shortcut fires only for key events routed through owner.
    explicit shortcut(circle::scene& owner);
    // Follows the scene of parent, also when that changes later. The
    // visibility and enabled state of parent do not matter, as in QML.
    explicit shortcut(item& parent);
    ~shortcut() override;

private:
    bool matches(const circle::scene& event_scene,
                 const key_event& event) const;
    void initialize();
    const circle::scene* owner_scene() const;
    void update_text();

    circle::scene* owner_{};
    item_ptr parent_;
    circle::runtime* runtime_{};

    friend class runtime;
};

} // namespace circle
