#pragma once

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/utils/gfx.hpp>

namespace circle {

class window
{
public: /*properties*/
    property<unit> width;
    property<unit> height;
    ptr<window_content_item> content_item;

public:
    window(unsigned w = 600, unsigned h = 800);
    ~window();

    window& operator=(const window&) = delete;

    void show();
    void request_update();
    //void update();

protected:
    void handle_event(const event& event);
    void redraw();

private:
    void on_resized(int w, int h);

private:
    gfx::window_context ctx_;
    bool dirty_{};
    bool resized_{};

    friend class ::circle::application;
};

} // namespace circle
