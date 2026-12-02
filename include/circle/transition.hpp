#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/number_animation.hpp>
#include <optional>

namespace circle {
class CIRCLE_API transition_playback
{
public:
    transition_playback() = default;
    transition_playback(const transition_playback&) = delete;
    transition_playback& operator=(const transition_playback&) = delete;
    ~transition_playback();
    void stop();

private:
    struct property_state;
    void release_properties();
    std::vector<std::shared_ptr<property_state>> properties_;
    std::vector<ptr<number_animation>> animations_;
    std::function<void()> finished_;
    std::size_t remaining_{};
    friend class transition;
};

class CIRCLE_API transition : public object
{
public:
    property<bool> enabled{true};
    void animate(property<unit> item::* target, std::optional<unit> from = {},
                 std::optional<unit> to = {}, int duration = 250,
                 easing_curve easing = circle::easing::linear);
    std::shared_ptr<transition_playback>
        run(item& target, std::function<void()> finished = {},
            std::optional<rect> previous_geometry = {}) const;

private:
    struct animation_spec
    {
        property<unit> item::* target;
        std::optional<unit> from, to;
        int duration;
        easing_curve easing;
    };
    std::vector<animation_spec> animations_;
};
} // namespace circle
