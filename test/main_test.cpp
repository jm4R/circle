#include "private/apple_keys.hpp"

#define CATCH_CONFIG_RUNNER
#include <catch2/catch.hpp>

int main(int argc, char* argv[])
{
    // The tests press the same keys on every system; apple_keys_test.cpp
    // covers macOS.
    circle::detail::set_apple_keyboard_for_test(false);
    return Catch::Session().run(argc, argv);
}
