#pragma once

class custom_view
{
public:
    virtual ~custom_view() = default;
    virtual void init(void* context) = 0;
    virtual void set_size(int width, int height) = 0;
    virtual void on_update(float seconds) = 0;
    virtual void on_render() = 0;
    virtual float animation_value() const = 0;
    virtual bool queue_event() = 0;
    virtual const void* circle_core_image() const = 0;
};

#if defined(_WIN32)
#    define PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#    define PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

using create_custom_view_fn = custom_view* (*)();
using destroy_custom_view_fn = void (*)(custom_view*);
