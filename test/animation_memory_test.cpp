#include <catch2/catch.hpp>
#include <circle/animation_driver.hpp>
#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <cstdlib>
#include <new>

namespace {
thread_local long fail_after = -1;
thread_local std::size_t allocations = 0;
class manual_driver : public circle::animation_driver
{
public:
    using animation_driver::advance;
    int starts{}, stops{};

private:
    void started() override { ++starts; }
    void stopped() override { ++stops; }
};
void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}
} // namespace

void* operator new(std::size_t size)
{
    if (fail_after == 0)
    {
        fail_after = -1;
        throw std::bad_alloc{};
    }
    if (fail_after > 0)
    {
        --fail_after;
    }
    if (auto p = std::malloc(size ? size : 1))
    {
        ++allocations;
        return p;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size)
{
    return ::operator new(size);
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    try
    {
        return ::operator new(size);
    }
    catch (...)
    {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    try
    {
        return ::operator new[](size);
    }
    catch (...)
    {
        return nullptr;
    }
}
void operator delete(void* p, const std::nothrow_t&) noexcept
{
    std::free(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept
{
    std::free(p);
}
void operator delete(void* p) noexcept
{
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}
void operator delete[](void* p) noexcept
{
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

TEST_CASE("Animation allocation and constructor rollback checks")
{
    using namespace circle;
    application app;
    auto driver = std::make_unique<manual_driver>();
    auto* clock = driver.get();
    app.install_animation_driver(std::move(driver));

    // Fail each successive allocation, including those after intercept().
    bool completed = false;
    int failures = 0;
    for (long index = 0; index < 64 && !completed; ++index)
    {
        property<unit> target{1.f};
        auto animation = make_ptr<number_animation>();
        fail_after = index;
        try
        {
            auto b = std::make_unique<behavior<unit>>(target, std::move(animation));
            fail_after = -1;
            completed = true;
        }
        catch (const std::bad_alloc&)
        {
            fail_after = -1;
            ++failures;
        }
        auto registration = target.intercept([](change_request<unit>&) {});
        target = 2.f;
        require(*target == 2.f && registration.valid(),
                "Failed constructor left a stale registration");
        require(!clock->running(),
                "Failed constructor left an animation running");
    }
    require(completed && failures > 0, "Allocation failure sweep incomplete");

    property<unit> target{0.f};
    auto animation = make_ptr<number_animation>();
    animation->duration = 100;
    behavior b{target, std::move(animation)};
    target = 100.f; // initial registration may allocate
    const auto before_tick = allocations;
    clock->advance(25);
    require(allocations == before_tick && *target == 25.f,
            "First full animation tick allocated or gave a wrong sample");
    const auto before_restart = allocations;
    target = 125.f;
    require(allocations == before_restart, "Active restart allocated");
    require(clock->starts == 1 && clock->stops == 0,
            "Active restart stopped/restarted the driver");
    const auto before_frames = allocations;
    clock->advance(50);
    clock->advance(50);
    require(allocations == before_frames && *target == 125.f,
            "Full ticks including completion allocated");
    require(!clock->running(), "Completed animation stayed registered");
    const auto before_reuse = allocations;
    target = 225.f;
    clock->advance(100);
    require(allocations == before_reuse && *target == 225.f,
            "Previously completed animator did not reuse its registration");
}
