#include "window_services.hpp"
#include <SDL3/SDL_loadso.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <memory>

#if defined(_WIN32)
#    include <windows.h>
#elif defined(__linux__) && __has_include(<X11/Xlib.h>)
#    include <X11/Xlib.h>
#endif

namespace circle::detail {
bool start_system_move(SDL_Window* window)
{
    if (!window)
    {
        return false;
    }
    const auto properties = SDL_GetWindowProperties(window);
#if defined(_WIN32)
    auto handle = static_cast<HWND>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!handle)
    {
        return false;
    }
    ReleaseCapture();
    return PostMessageW(handle, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0) != 0;
#elif defined(__linux__) && __has_include(<X11/Xlib.h>)
    auto* display = static_cast<Display*>(SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
    const auto handle = static_cast<::Window>(SDL_GetNumberProperty(
        properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
    if (!display || !handle)
    {
        return false;
    }
    std::unique_ptr<SDL_SharedObject, decltype(&SDL_UnloadObject)> library{
        SDL_LoadObject("libX11.so.6"), SDL_UnloadObject};
    if (!library)
    {
        return false;
    }
    auto query = reinterpret_cast<decltype(&XQueryPointer)>(
        SDL_LoadFunction(library.get(), "XQueryPointer"));
    auto atom = reinterpret_cast<decltype(&XInternAtom)>(
        SDL_LoadFunction(library.get(), "XInternAtom"));
    auto ungrab = reinterpret_cast<decltype(&XUngrabPointer)>(
        SDL_LoadFunction(library.get(), "XUngrabPointer"));
    auto send = reinterpret_cast<decltype(&XSendEvent)>(
        SDL_LoadFunction(library.get(), "XSendEvent"));
    auto flush = reinterpret_cast<decltype(&XFlush)>(
        SDL_LoadFunction(library.get(), "XFlush"));
    if (!query || !atom || !ungrab || !send || !flush)
    {
        return false;
    }
    ::Window root{}, child{};
    int root_x{}, root_y{}, local_x{}, local_y{};
    unsigned buttons{};
    if (!query(display, handle, &root, &child, &root_x, &root_y, &local_x,
               &local_y, &buttons) ||
        !(buttons & Button1Mask))
    {
        return false;
    }
    XEvent request{};
    request.xclient.type = ClientMessage;
    request.xclient.display = display;
    request.xclient.window = handle;
    request.xclient.message_type = atom(display, "_NET_WM_MOVERESIZE", False);
    request.xclient.format = 32;
    request.xclient.data.l[0] = root_x;
    request.xclient.data.l[1] = root_y;
    request.xclient.data.l[2] = 8;
    request.xclient.data.l[3] = 1;
    request.xclient.data.l[4] = 1;
    SDL_CaptureMouse(false);
    ungrab(display, CurrentTime);
    const bool accepted =
        send(display, root, False,
             SubstructureNotifyMask | SubstructureRedirectMask, &request) != 0;
    flush(display);
    return accepted;
#elif defined(__APPLE__)
    auto* handle = SDL_GetPointerProperty(
        properties, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    if (!handle)
    {
        return false;
    }
    std::unique_ptr<SDL_SharedObject, decltype(&SDL_UnloadObject)> library{
        SDL_LoadObject("/usr/lib/libobjc.A.dylib"), SDL_UnloadObject};
    if (!library)
    {
        return false;
    }
    auto get_class = reinterpret_cast<void* (*)(const char*)>(
        SDL_LoadFunction(library.get(), "objc_getClass"));
    auto selector = reinterpret_cast<void* (*)(const char*)>(
        SDL_LoadFunction(library.get(), "sel_registerName"));
    auto message = SDL_LoadFunction(library.get(), "objc_msgSend");
    if (!get_class || !selector || !message)
    {
        return false;
    }
    auto query = reinterpret_cast<void* (*)(void*, void*)>(message);
    auto application =
        query(get_class("NSApplication"), selector("sharedApplication"));
    auto event = query(application, selector("currentEvent"));
    if (!event)
    {
        return false;
    }
    reinterpret_cast<void (*)(void*, void*, void*)>(message)(
        handle, selector("performWindowDragWithEvent:"), event);
    return true;
#else
    return false;
#endif
}
} // namespace circle::detail
