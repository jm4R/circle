#include "plugin_contract.hpp"

#include <circle/embedded_view.hpp>
#include <circle/event.hpp>
#include <circle/number_animation.hpp>
#include <circle/rectangle.hpp>

#include <chrono>
#include <memory>
#include <stdexcept>
#if defined(_WIN32)
#    include <windows.h>
#else
#    include <dlfcn.h>
#endif

#ifndef CIRCLE_PLUGIN_ANIMATION_TARGET
#    error CIRCLE_PLUGIN_ANIMATION_TARGET must be defined
#endif

namespace {
class plugin_view final : public custom_view
{
public:
    void init(void* context) override
    {
        view_.initialize_opengl(context);
        if (!root_)
        {
            root_ = view_.make_content<circle::rectangle>();
            root_->height = 48;
            root_->layer.enabled = true;
            animation_ = view_.invoke([&] {
                return circle::make_ptr<circle::number_animation>(value_);
            });
            animation_->to = CIRCLE_PLUGIN_ANIMATION_TARGET;
            animation_->duration = 100;
            animation_->start();
        }
    }

    void set_size(int width, int height) override
    {
        view_.set_size(width, height);
        root_->width = static_cast<circle::unit>(width);
        root_->height = static_cast<circle::unit>(height);
    }

    void on_update(float seconds) override
    {
        view_.update(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::duration<float>{seconds}));
    }

    void on_render() override
    {
        if (view_.render({circle::render_background::transparent}) !=
            circle::render_result::rendered)
            throw std::runtime_error("plugin render failed");
    }

    float animation_value() const override { return *value_; }
    bool queue_event() override
    {
        circle::event value;
        value.type = circle::event_type::text_input;
        value.text_input.text = "discard on unload";
        return view_.post_event(std::move(value));
    }


    const void* circle_core_image() const override
    {
#if defined(_WIN32)
        HMODULE module{};
        const auto address = reinterpret_cast<const char*>(&circle::key_name);
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           address, &module);
        return module;
#else
        Dl_info info{};
        dladdr(reinterpret_cast<const void*>(&circle::key_name), &info);
        return info.dli_fbase;
#endif
    }

private:
    circle::embedded_view view_;
    circle::property<circle::unit> value_{0};
    circle::ptr<circle::rectangle> root_;
    circle::ptr<circle::number_animation> animation_;
};
} // namespace

PLUGIN_EXPORT custom_view* create_custom_view() { return new plugin_view; }
PLUGIN_EXPORT void destroy_custom_view(custom_view* value) { delete value; }
