#include <SDL3/SDL_keyboard.h>
#include <circle/animation_driver.hpp>
#include <circle/application.hpp>
#include <circle/column.hpp>
#include <circle/image.hpp>
#include <circle/list_view.hpp>
#include <circle/mouse_area.hpp>
#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/text.hpp>
#include <circle/text_edit.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

int main(int argc, char* args[])

{
    using namespace circle;

    application app;
    window window;

    app.install_animation_driver(make_vsync_driver());

    // rectangle
    auto r1 = window.content_item->add<rectangle>();
    r1->anchors.fill(r1->parent);
    r1->anchors.margins = 10;
    r1->radius = 18;
    r1->color = 0x800020;

    // rectangle with gradient
    auto r2 = r1->add<rectangle>();
    r2->anchors.fill(r1);
    r2->anchors.set_right(r1, anchors::horizontal_center);
    r2->anchors.margins = 30;
    r2->radius = BIND((r2->height, rh), rh / 3);
    r2->gradient = gradient{gradient::vertical,
                            {
                                gradient_stop{0, 0xe6c47e},
                                gradient_stop{0.05, 0x936a29},
                                gradient_stop{0.47, 0xe9be5a},
                                gradient_stop{0.82, 0x7a4b1e},
                                gradient_stop{1, 0x996632},
                            }};

    auto mouse = r2->add<mouse_area>();
    mouse->anchors.fill(r2);

    r1->color =
        BIND((mouse->contains_press, cm), color{cm ? 0x800020u : 0xff0020u});

    // item
    auto it1 = r1->add<item>();
    it1->anchors.fill(r1);
    it1->anchors.set_left(r1, anchors::horizontal_center);
    it1->anchors.margins = 30;
    {
        // column
        auto col = it1->add<column>();
        {
            for (int i = 0; i < 25; ++i)
            {
                auto r1 = col->add<rectangle>();
                r1->width = i * 3 + 2;
                r1->height = 10;
                r1->color = color{std::uint8_t(i * 10), 128, 128, 64};
            }
        }
        col->top_padding = 3;
        col->left_padding = 4;
        col->spacing = 1;

        // row
        auto rr = it1->add<row>();
        {
            for (int i = 0; i < 25; ++i)
            {
                auto r1 = rr->add<rectangle>();
                r1->width = 3;
                r1->height = i * 10 + 2;
                r1->color = color{std::uint8_t(i * 10), 128, 128};
            }
        }
        rr->top_padding = 3;
        rr->left_padding = 4;
        rr->spacing = 1;
    }

    auto img = window.content_item->add<image>();
    img->source = "test.png";

    auto txt = window.content_item->add<text>();
    txt->font.point_size = 24;
    txt->color = BIND((txt->x, x), color(80, x / 2, 80, 255 - x / 2));
    txt->value = "Circle it is!";
    txt->anchors.set_top(img, anchors::bottom);
    txt->x = 30;

    // keyboard focus demo
    auto focus_box = window.content_item->add<rectangle>();
    focus_box->width = 220;
    focus_box->height = 60;
    focus_box->x = 20;
    focus_box->y = 680;
    focus_box->radius = 8;
    focus_box->border_width = 2;
    focus_box->color = color{0x2a2a2a};
    focus_box->border_color =
        BIND((focus_box->focus, f), color{f ? 0x4a9fffU : 0x555555U});

    auto key_label = focus_box->add<text>();
    key_label->font.point_size = 14;
    key_label->color = color{0xeeeeee};
    key_label->value = "click to focus";
    key_label->x = 10;
    key_label->y = 20;

    auto focus_ma = focus_box->add<mouse_area>();
    focus_ma->anchors.fill(focus_box);
    focus_ma->clicked.connect([&] { focus_box->focus = true; });

    focus_box->key_pressed.connect([kl = key_label.get()](key_event& ev) {
        if (ev.key == SDLK_ESCAPE)
        {
            kl->value = "click to focus";
            return;
        }
        kl->value = "key: " + std::string{SDL_GetKeyName(ev.key)};
        ev.accepted = true;
    });

    timer t;
    t.interval = 20;
    t.triggered.connect([&] {
        static int dx = 2;
        txt->x = txt->x + dx;
        r1->radius = r1->radius + dx;
        if (txt->x == 0 || txt->x == 300)
        {
            dx *= -1;
        }
    });
    t.repeat = true;
    t.start();

    auto ball = window.content_item->add<rectangle>();
    ball->width = 40;
    ball->height = 40;
    ball->radius = 20;
    ball->y = 760;
    ball->color = color{0xff6b35};

    auto anim_fwd = make_ptr<number_animation>(ball->x);
    auto anim_back = make_ptr<number_animation>(ball->x);

    anim_fwd->from = 20;
    anim_fwd->to = 500;
    anim_fwd->duration = 1500;
    anim_fwd->easing = easing::out_bounce;

    anim_back->from = 500;
    anim_back->to = 20;
    anim_back->duration = 600;
    anim_back->easing = easing::in_out_cubic;

    anim_fwd->finished.connect([&anim_back] { anim_back->start(); });
    anim_back->finished.connect([&anim_fwd] { anim_fwd->start(); });

    anim_fwd->start();

    auto fps_label = window.content_item->add<text>();
    fps_label->font.point_size = 14;
    fps_label->color = yellow;
    fps_label->x = 10;
    fps_label->y = 10;
    fps_label->value = "FPS: --";

    static int frame_count = 0;
    window.frame_rendered.connect([] { ++frame_count; });

    timer fps_timer;
    fps_timer.interval = 1000;
    fps_timer.repeat = true;
    fps_timer.triggered.connect([fl = fps_label.get()] {
        fl->value = "FPS: " + std::to_string(frame_count);
        frame_count = 0;
    });
    fps_timer.start();

    auto edit_box = window.content_item->add<rectangle>();
    edit_box->x = 260;
    edit_box->y = 680;
    edit_box->width = 260;
    edit_box->height = 36;
    edit_box->radius = 6;
    edit_box->color = color{0x1f1f1f};
    edit_box->border_width = 2;

    auto edit = edit_box->add<text_edit>();
    edit->x = 8;
    edit->y = 8;
    edit->font.point_size = 16;
    edit->color = white;
    edit->value = "edit me";
    edit_box->border_color =
        BIND((edit->focus, f), color{f ? 0x4a9fffU : 0x555555U});
    edit->editing_finished.connect(
        [e = edit.get()] { e->value = e->value.get() + "!"; });

    // list view demo (virtual scrolling — only visible items exist)
    auto lv_bg = window.content_item->add<rectangle>();
    lv_bg->x = 20;
    lv_bg->y = 350;
    lv_bg->width = 250;
    lv_bg->height = 200;
    lv_bg->radius = 8;
    lv_bg->color = color{0x1a1a2e};

    vector_model<std::string> model;
    for (int i = 0; i < 10000; ++i)
    {
        model.append("Wpis " + std::to_string(i + 1));
    }

    auto lv = lv_bg->add<list_view<std::string>>();
    lv->anchors.fill(lv_bg);
    lv->cell_size = 38;
    lv->set_delegate<rectangle>(
        [](rectangle& r, property<int>& index, property<std::string>& data) {
            r.x = 10;
            r.height = 32;
            r.radius = 6;
            r.color = BIND((index, i), color(std::uint8_t(50 + (i % 20) * 10),
                                             std::uint8_t(80 + (i % 30) * 5),
                                             std::uint8_t(200 - (i % 25) * 8)));
            auto label = r.add<text>();
            label->value = BIND_EQ(data);
            label->color = white;
            label->font.point_size = 14;
            label->x = 10;
            label->y = 8;
        });
    lv->set_model(model);

    // the same model shown horizontally
    auto hlv_bg = window.content_item->add<rectangle>();
    hlv_bg->x = 20;
    hlv_bg->y = 570;
    hlv_bg->width = 250;
    hlv_bg->height = 60;
    hlv_bg->radius = 8;
    hlv_bg->color = color{0x1a1a2e};

    auto hlv = hlv_bg->add<list_view<std::string>>();
    hlv->anchors.fill(hlv_bg);
    hlv->orientation = list_view_base::horizontal;
    hlv->cell_size = 90;
    hlv->set_delegate<rectangle>(
        [](rectangle& r, property<int>& index, property<std::string>& data) {
            r.y = 10;
            r.width = 84;
            r.radius = 6;
            r.color = BIND((index, i), color(std::uint8_t(200 - (i % 25) * 8),
                                             std::uint8_t(80 + (i % 30) * 5),
                                             std::uint8_t(50 + (i % 20) * 10)));
            auto label = r.add<text>();
            label->value = BIND_EQ(data);
            label->color = white;
            label->font.point_size = 12;
            label->x = 8;
            label->y = 8;
        });
    hlv->set_model(model);

    window.show();
    app.exec();
    return 0;
}
