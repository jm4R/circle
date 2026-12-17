#include <circle/item.hpp>
#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <catch2/catch.hpp>

#include <chrono>
#include <memory>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

namespace {
class counted_item : public item
{
public:
    int* destructions{};
    ~counted_item() override
    {
        if (destructions)
        {
            ++*destructions;
        }
    }
    void request_polish() { set_polish_needed(); }
};
} // namespace

TEST_CASE(
    "Repeated subtree transfers preserve ownership and discard stale polish",
    "[lifetime][item][scene]")
{
    runtime host;
    scene survivor{host, 32, 32};
    int destructions = 0;
    for (int generation = 0; generation < 64; ++generation)
    {
        auto source = std::make_unique<scene>(host, 32, 32);
        auto subtree = source->content_item()->add<item>();
        std::vector<tracking_ptr<counted_item>> observers;
        for (int index = 0; index < 32; ++index)
        {
            auto child = subtree->add<counted_item>();
            child->destructions = &destructions;
            child->request_polish();
            observers.push_back(child);
        }
        survivor.content_item()->add(subtree);
        REQUIRE(subtree->scene() == &survivor);
        source.reset();
        survivor.content_item()->polish_tree();
        REQUIRE(destructions == generation * 32);
        for (const auto& observer : observers)
        {
            REQUIRE(observer);
            REQUIRE(observer->scene() == &survivor);
        }
        auto destination = make_ptr<item>();
        destination->add(subtree);
        REQUIRE_FALSE(subtree->scene());
        destination = nullptr;
        REQUIRE_FALSE(subtree);
        for (const auto& observer : observers)
        {
            REQUIRE_FALSE(observer);
        }
        REQUIRE(destructions == (generation + 1) * 32);
        survivor.content_item()->polish_tree();
    }
}

TEST_CASE("Repeated runtime replacement cancels pending timers and animations",
          "[lifetime][runtime]")
{
    runtime survivor;
    int timer_callbacks = 0;
    for (int generation = 0; generation < 128; ++generation)
    {
        {
            runtime replacement;
            runtime_activation activate{replacement};
            property<unit> value{0};
            auto animation =
                std::make_unique<number_animation>(replacement, value);
            animation->to = 100;
            animation->duration = 100;
            animation->start();
            auto timeout = std::make_unique<timer>(replacement);
            timeout->interval = 1;
            timeout->repeat = true;
            timeout->triggered.connect([&] { ++timer_callbacks; });
            timeout->start();
            replacement.advance(1ms);
            REQUIRE(timer_callbacks == generation + 1);
            REQUIRE(*value == Approx(1));
            timeout.reset();
            animation.reset();
            const auto state = replacement.advance(1s);
            REQUIRE_FALSE(state.next_timer);
            REQUIRE_FALSE(state.continuous_frames);
            REQUIRE(timer_callbacks == generation + 1);
            REQUIRE(*value == Approx(1));
        }
        REQUIRE(runtime::current() == &survivor);
        const auto state = survivor.advance(1s);
        REQUIRE_FALSE(state.next_timer);
        REQUIRE_FALSE(state.continuous_frames);
        REQUIRE(timer_callbacks == generation + 1);
    }
}
