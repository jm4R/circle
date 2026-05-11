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
    void on_key_event(const SDL_KeyboardEvent& sev);
    void on_resized(int w, int h);
    void set_focus(item* new_focus);
    item* focused_item() { return focused_item_.get(); }
    const item* focused_item() const { return focused_item_.get(); }

private:
    gfx::window_context ctx_;
    bool dirty_{};
    bool resized_{};
    item_ptr focused_item_;

    friend class ::circle::application;
    friend class ::circle::item;
};

} // namespace circle
