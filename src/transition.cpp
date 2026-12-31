#include <circle/behavior.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/transition.hpp>

namespace circle {

struct transition_playback::property_state
{
    item_ptr target;
    interceptor_handle<unit> publication;
    std::function<void()> resume;
    unit original{};
    bool restore{}, requested{};
    bool active{true};

    void release()
    {
        if (!std::exchange(active, false))
        {
            return;
        }
        if (target && (restore || requested))
        {
            publication.publish(original);
        }
        if (resume)
        {
            resume();
        }
        else
        {
            publication.reset();
        }
    }
    ~property_state() { release(); }
};

void transition_playback::release_properties()
{
    auto properties = std::exchange(properties_, {});
    for (auto& value : properties)
    {
        value->release();
    }
}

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
    release_properties();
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
        auto value = std::make_shared<transition_playback::property_state>();
        value->target = item::tracking_from(&target);
        value->original = *property;
        value->restore =
            spec.target == &item::opacity || spec.target == &item::scale;
        const auto requested = [weak = std::weak_ptr{value}](unit goal) {
            if (auto value = weak.lock())
            {
                value->original = goal;
                value->requested = true;
            }
        };
        value->publication = behavior<unit>::suspend(property, requested,
                                               value->resume, value->original);
        if (!value->publication.valid())
        {
            value->publication =
                property.intercept([requested](change_request<unit>& request) {
                    requested(request.value());
                    request.defer();
                });
        }
        playback->properties_.push_back(value);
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
        auto animation = make_ptr<number_animation>(*runtime);
        animation->set_output(
            [value](unit sample) { value->publication.publish(sample); });
        animation->from = spec.from.value_or(initial);
        animation->to = spec.to.value_or(*property);
        value->publication.publish(*animation->from);
        if (!value->target)
        {
            playback->stop();
            return playback;
        }
        animation->duration = spec.duration;
        animation->easing = spec.easing;
        animation->finished +=
            [weak = std::weak_ptr<transition_playback>{playback}] {
                if (auto value = weak.lock(); value && --value->remaining_ == 0)
                {
                    value->release_properties();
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
