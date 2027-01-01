#include <circle/application.hpp>
#include <circle/version.hpp>
#include <circle/window.hpp>

#include <SDL3/SDL_log.h>

#include <catch2/catch.hpp>

#include <string>

using namespace circle;

TEST_CASE("The library reports the version of its headers", "[version]")
{
    CHECK(library_version() == header_version);
    CHECK(version_number{0, 2, 0} > version_number{0, 1, 9});
    CHECK(header_version >= version_number{0, 1, 0});
}

TEST_CASE("Opening a window writes nothing to the log", "[version]")
{
    SDL_LogOutputFunction previous{};
    void* previous_data{};
    SDL_GetLogOutputFunction(&previous, &previous_data);
    std::string written;
    SDL_SetLogOutputFunction(
        [](void* target, int, SDL_LogPriority, const char* message) {
            *static_cast<std::string*>(target) += message;
        },
        &written);
    {
        application host;
        window shown{100, 50};
        shown.show();
    }
    SDL_SetLogOutputFunction(previous, previous_data);
    CHECK(written.empty());
}
