// The program and plugins that it loads show items in one scene.

#include "shared_scene_contract.hpp"

#include <circle/all.hpp>

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#if defined(_WIN32)
#    include <windows.h>
#else
#    include <dlfcn.h>
#endif

using namespace circle;

namespace {

void require(bool condition, const std::string& message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class loaded_plugin
{
public:
    explicit loaded_plugin(const char* path) : path_{path}
    {
#if defined(_WIN32)
        handle_ = LoadLibraryA(path);
#else
        handle_ = dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
        require(handle_ != nullptr, "cannot load " + path_);
    }

    ~loaded_plugin() { unload(); }
    loaded_plugin(const loaded_plugin&) = delete;
    loaded_plugin& operator=(const loaded_plugin&) = delete;

    template <typename Function>
    Function symbol(const char* name) const
    {
#if defined(_WIN32)
        const auto value = GetProcAddress(handle_, name);
#else
        const auto value = dlsym(handle_, name);
#endif
        require(value != nullptr, std::string{"missing symbol "} + name);
        return reinterpret_cast<Function>(value);
    }

    void unload()
    {
        if (!handle_)
        {
            return;
        }
#if defined(_WIN32)
        FreeLibrary(handle_);
#else
        dlclose(handle_);
#endif
        handle_ = {};
    }

    bool loaded() const
    {
#if defined(_WIN32)
        return GetModuleHandleA(path_.c_str()) != nullptr;
#else
        void* handle = dlopen(path_.c_str(), RTLD_NOW | RTLD_NOLOAD);
        if (handle)
        {
            dlclose(handle);
        }
        return handle != nullptr;
#endif
    }

private:
    std::string path_;
#if defined(_WIN32)
    HMODULE handle_{};
#else
    void* handle_{};
#endif
};

class host
{
public:
    host()
    {
        own_->y = 60;
        own_->width = 60;
        own_->height = 30;
        own_->text = BIND_EQ(state_.caption);
    }

    void show_part_of(const loaded_plugin& plugin)
    {
        ptr<item> part;
        plugin.symbol<create_part_fn>("create_part")(state_, part);
        view_.content_item()->add(part);

        state_.position = 20;
        require(*part->x == 40, "the plugin does not follow the program");
        property<unit> right{
            BIND((part->x, x), (part->width, width), x + width)};
        state_.position = 30;
        require(*right == 120, "the program does not follow the plugin");

        render();
        require(red_at(62, 45), "the plugin's part is not painted");
        state_.caption = "changed";
        const auto pressed = find_button(*part);
        require(pressed && *pressed->text == "changed" &&
                    *own_->text == "changed",
                "the program does not recognize the plugin's button");

        int noticed = 0;
        pressed->clicked += [&] { ++noticed; };
        const int clicks = *state_.clicks;
        click({80, 10});
        require(*state_.clicks == clicks + 1 && noticed == 1,
                "the click did not reach both");

        part.reset();
        state_.position = 10;
        state_.caption = "first";
        click({80, 10});
        render();
        require(!red_at(62, 45) && *state_.clicks == clicks + 1,
                "something of the plugin is left");
    }

private:
    static tracking_ptr<button> find_button(const item& parent)
    {
        for (const auto& child : parent.children())
        {
            if (auto* value = dynamic_cast<button*>(child.get()))
            {
                return item::tracking_from(value);
            }
        }
        return {};
    }

    void click(point at)
    {
        pointer_event value;
        value.position = at;
        value.button = mouse_button::left;
        value.type = pointer_event_type::press;
        value.buttons = mouse_buttons::left;
        view_.send_pointer_event(value);
        value.type = pointer_event_type::release;
        value.buttons = mouse_buttons::none;
        view_.send_pointer_event(value);
    }

    void render() { view_.render(target_); }

    bool red_at(unsigned x, unsigned y) const
    {
        const auto* pixel = static_cast<const std::uint8_t*>(target_.pixels()) +
                            y * target_.row_bytes() + x * 4;
        return pixel[0] > 200 && pixel[1] < 60 && pixel[2] < 60;
    }

    runtime services_;
    shared_state state_;
    scene view_{services_, 200, 100};
    tracking_ptr<button> own_ = view_.content_item()->add<button>();
    raster_target target_{200, 100};
};

bool has_assertions(const loaded_plugin& plugin)
{
    return plugin.symbol<built_with_assertions_fn>("built_with_assertions")();
}

} // namespace

int main(int argc, char** argv)
{
    try
    {
        require(argc == 3, "expected a plugin with and one without assertions");
        for (int round = 0; round < 3; ++round)
        {
            loaded_plugin with_assertions{argv[1]};
            loaded_plugin without_assertions{argv[2]};
            require(has_assertions(with_assertions) &&
                        !has_assertions(without_assertions),
                    "the plugins are not built differently");
            for (const auto* plugin : {&with_assertions, &without_assertions})
            {
                version_number compiled;
                plugin->symbol<plugin_version_fn>("plugin_version")(compiled);
                require(compiled == library_version(), "other version");
            }
            {
                // Objects of the program hold code of the plugins even after
                // their parts are gone, so the plugins stay loaded longer.
                host program;
                for (int part = 0; part < 2; ++part)
                {
                    program.show_part_of(with_assertions);
                    program.show_part_of(without_assertions);
                }
            }
            with_assertions.unload();
            without_assertions.unload();
#if defined(__linux__)
            require(!with_assertions.loaded() && !without_assertions.loaded(),
                    "the plugins are still loaded");
#endif
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
