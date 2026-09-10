#include <circle/application.hpp>
#include <circle/button.hpp>
#include <circle/popup.hpp>
#include <circle/window.hpp>

#include <cstdio>
#include <cstdlib>

namespace {

void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

} // namespace

int main()
{
    using namespace circle;

    application app;
    window win{320, 200};

    auto previous = make_ptr<button>();
    previous->width = 80;
    previous->height = 32;
    win.content_item->add(previous);
    previous->focus = true;

    auto value = make_ptr<popup>();
    value->width = 120;
    value->height = 60;
    win.content_item->add(value);
    value->open_at(20, 30);

    require(value->parent == win.overlay.get(),
            "Popup was not moved to the window overlay");
    require(win.overlay->find_mouse_target(25, 35) == value.get(),
            "Popup did not win hit testing above window content");
    require(win.active_focus_item().get() == value.get(),
            "Popup did not take focus");

    value->close();
    require(win.active_focus_item().get() == previous.get(),
            "Popup did not restore previous focus");

    value->modal = true;
    value->open_at(20, 30);
    auto* outside = win.overlay->find_mouse_target(2, 2);
    require(outside && outside != previous.get() && outside != value.get(),
            "Modal popup did not block input outside its bounds");

    std::puts("Popup overlay and focus checks passed");
}
