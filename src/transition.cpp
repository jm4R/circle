#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/transition.hpp>

namespace circle {

transition_playback::~transition_playback()
{
    stop();
}
void transition_playback::stop()
{
    finished_ = {};
    for (auto& animation : animations_)
    {
        animation->stop();
    }
}

void transition::animate(property<unit> item::* target,
                         std::optional<unit> from, std::optional<unit> to,
                         int duration, easing_curve easing)
{
    animations_.push_back({target, from, to, duration, easing});
}

std::shared_ptr<transition_playback>
    transition::run(item& target, std::function<void()> finished,
                    std::optional<rect> previous) const
{
    auto playback = std::make_shared<transition_playback>();
    playback->finished_ = std::move(finished);
    auto* runtime = target.scene() ? &target.scene()->runtime_service()
                                   : runtime::current();
    if (!enabled || animations_.empty() || !runtime)
    {
        if (playback->finished_)
        {
            playback->finished_();
        }
        return playback;
    }
    playback->remaining_ = animations_.size();
    for (const auto& spec : animations_)
    {
        auto& property = target.*spec.target;
        unit initial = *property;
        if (previous)
        {
            if (spec.target == &item::x)
            {
                initial = previous->x;
            }
            else if (spec.target == &item::y)
            {
                initial = previous->y;
            }
            else if (spec.target == &item::width)
            {
                initial = previous->width;
            }
            else if (spec.target == &item::height)
            {
                initial = previous->height;
            }
        }
        auto animation = make_ptr<number_animation>(*runtime, property);
        animation->from = spec.from.value_or(initial);
        animation->to = spec.to.value_or(*property);
        property = *animation->from;
        animation->duration = spec.duration;
        animation->easing = spec.easing;
        animation->finished +=
            [weak = std::weak_ptr<transition_playback>{playback}] {
                if (auto value = weak.lock(); value && --value->remaining_ == 0)
                {
                    if (auto finished = std::exchange(value->finished_, {}))
                    {
                        finished();
                    }
                }
            };
        playback->animations_.push_back(std::move(animation));
    }
    for (auto& animation : playback->animations_)
    {
        animation->start();
    }
    return playback;
}
} // namespace circle
