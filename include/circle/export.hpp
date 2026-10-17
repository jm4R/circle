#pragma once

#if defined(CIRCLE_STATIC) || defined(__EMSCRIPTEN__)
#    define CIRCLE_API
#elif defined(_WIN32)
#    if defined(CIRCLE_BUILDING_LIBRARY)
#        define CIRCLE_API __declspec(dllexport)
#    else
#        define CIRCLE_API __declspec(dllimport)
#    endif
#elif defined(__GNUC__) || defined(__clang__)
#    define CIRCLE_API __attribute__((visibility("default")))
#else
#    define CIRCLE_API
#endif
