#pragma once

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/version.hpp>

#include <string>

#if defined(_WIN32)
#    define PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#    define PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// What the program and the plugin share. Both may hold and observe it.
struct shared_state
{
    circle::property<circle::unit> position{10};
    circle::property<std::string> caption{"first"};
    circle::property<int> clicks{0};
};

using create_part_fn = void (*)(shared_state&, circle::ptr<circle::item>&);
using built_with_assertions_fn = bool (*)();
using plugin_version_fn = void (*)(circle::version_number&);
