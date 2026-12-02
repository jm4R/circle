// A small "now playing" dashboard built from Circle's core primitives
// (item/rectangle/text, anchors, list_view, behavior + number_animation,
// timers, mouse/keyboard input) - contrast this imperative style with
// examples/demo-declarative, which builds a comparable scene with the
// COMPONENT/CHILD declarative DSL instead.
#include <circle/application.hpp>
#include <circle/controls/button.hpp>
#include <circle/list_view.hpp>
#include <circle/mouse_area.hpp>
#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>
#include <circle/text_input.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>

#include "api_showcase.hpp"

namespace {

using namespace circle;

ptr<number_animation> animator(int duration,
                               easing_curve curve = easing::linear)
{
    auto value = make_ptr<number_animation>();
    value->duration = duration;
    value->easing = curve;
    return value;
}

std::vector<std::string> generate_tracks()
{
    static const std::vector<std::string> genres{
        "Ambient",  "Lo-fi",  "Synthwave", "Jazz Hop",
        "Chillhop", "Techno", "Downtempo", "Deep House"};
    std::vector<std::string> result;
    result.reserve(240);
    char buffer[8];
    for (int i = 1; i <= 240; ++i)
    {
        std::snprintf(buffer, sizeof(buffer), "%03d", i);
        result.push_back(std::string("Track ") + buffer + " \xC2\xB7 " +
                         genres[static_cast<std::size_t>(i) % genres.size()]);
    }
    return result;
}

std::string to_lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}

} // namespace

int main(int argc, char** argv)
{
    std::srand(static_cast<unsigned>(std::time(nullptr)));

    application app;
    window window{1000, 740};
    window.theme = dark_theme();
    auto dashboard = window.content_item->add<item>();
    dashboard->anchors.fill(window.content_item);

    const auto all_tracks = generate_tracks();

    auto background = dashboard->add<rectangle>();
    background->anchors.fill(background->parent);
    background->gradient =
        gradient{gradient::vertical, {{0, 0x11151c}, {1, 0x1b2230}}};

    auto title = dashboard->add<text>();
    title->x = 24;
    title->y = 20;
    title->font.pixel_size = 24;
    title->color = 0xf2f5f7;
    title->value = "Circle \xC2\xB7 Now Playing";

    auto fps_label = dashboard->add<text>();
    fps_label->anchors.set_right(dashboard, anchors::right);
    fps_label->anchors.margins = 24;
    fps_label->y = 24;
    fps_label->font.pixel_size = 12;
    fps_label->color = 0x5c6675;
    fps_label->value = "FPS: --";

    auto frame_count = std::make_shared<int>(0);
    window.frame_rendered.connect([frame_count] { ++*frame_count; });
    timer fps_timer;
    fps_timer.interval = 1000;
    fps_timer.repeat = true;
    fps_timer.triggered.connect([frame_count, fl = fps_label.get()] {
        fl->value = "FPS: " + std::to_string(*frame_count);
        *frame_count = 0;
    });
    fps_timer.start();

    // ---- Left panel: album art, progress, equalizer, volume -----------

    auto left_panel = dashboard->add<rectangle>();
    left_panel->x = 24;
    left_panel->y = 64;
    left_panel->width = 360;
    left_panel->height = 480;
    left_panel->radius = 16;
    left_panel->color = 0x1a2230;

    auto album_card = left_panel->add<rectangle>();
    album_card->anchors.set_left(left_panel, anchors::left);
    album_card->anchors.set_right(left_panel, anchors::right);
    album_card->anchors.margins = 20;
    album_card->y = 20;
    album_card->height = 190;
    album_card->radius = 14;
    album_card->gradient =
        gradient{gradient::vertical, {{0, 0x2b72d6}, {1, 0x1c3f7a}}};

    auto disc = album_card->add<rectangle>();
    disc->width = 110;
    disc->height = 110;
    disc->radius = 100;
    disc->color = 0x10151d;
    disc->border_width = 3;
    disc->border_color = argb(0x40ffffff);
    disc->anchors.center_in(album_card);

    auto disc_label = disc->add<rectangle>();
    disc_label->width = 26;
    disc_label->height = 26;
    disc_label->radius = 100;
    disc_label->color = 0x2b72d6;
    disc_label->anchors.center_in(disc);

    auto spin = make_ptr<number_animation>(disc->rotation);
    spin->from = 0;
    spin->to = 360;
    spin->duration = 4000;
    spin->loops = -1;
    spin->start();

    property<std::string> current_track{all_tracks.front()};

    auto now_playing = album_card->add<text>();
    now_playing->anchors.set_bottom(album_card, anchors::bottom);
    now_playing->anchors.set_horizontal_center(album_card,
                                               anchors::horizontal_center);
    now_playing->anchors.margins = 14;
    now_playing->font.pixel_size = 15;
    now_playing->color = 0xffffff;
    now_playing->value = BIND_EQ(current_track);

    auto progress_track = left_panel->add<rectangle>();
    progress_track->anchors.set_left(left_panel, anchors::left);
    progress_track->anchors.set_right(left_panel, anchors::right);
    progress_track->anchors.margins = 20;
    progress_track->y = 228;
    progress_track->height = 10;
    progress_track->radius = 5;
    progress_track->color = 0x10151d;

    auto progress_fill = progress_track->add<rectangle>();
    progress_fill->anchors.set_left(progress_track, anchors::left);
    progress_fill->anchors.set_top(progress_track, anchors::top);
    progress_fill->anchors.set_bottom(progress_track, anchors::bottom);
    progress_fill->radius = 5;
    progress_fill->color = 0x4a9fff;

    auto progress_anim = make_ptr<number_animation>(progress_fill->width);
    progress_anim->from = 0;
    progress_anim->to = 320;
    progress_anim->duration = 8000;
    progress_anim->loops = -1;
    progress_anim->start();

    auto eq_area = left_panel->add<item>();
    eq_area->anchors.set_left(left_panel, anchors::left);
    eq_area->anchors.set_right(left_panel, anchors::right);
    eq_area->anchors.margins = 20;
    eq_area->y = 256;
    eq_area->height = 90;

    constexpr int bar_count = 12;
    constexpr unit bar_gap = 4;
    const unit bar_width = (320 - bar_gap * (bar_count - 1)) / bar_count;
    std::vector<tracking_ptr<rectangle>> bars;
    for (int i = 0; i < bar_count; ++i)
    {
        auto bar = eq_area->add<rectangle>();
        bar->x = i * (bar_width + bar_gap);
        bar->width = bar_width;
        bar->height = 18;
        bar->radius = 4;
        bar->color = 0x28a493;
        bar->anchors.set_bottom(eq_area, anchors::bottom);
        bar->behavior_on(bar->height, animator(320, easing::in_out_quad));
        bars.push_back(bar);
    }

    timer eq_timer;
    eq_timer.interval = 350;
    eq_timer.repeat = true;
    eq_timer.triggered.connect([&bars] {
        for (auto& bar : bars)
        {
            bar->height = 10 + std::rand() % 72;
        }
    });
    eq_timer.start();

    auto volume_box = left_panel->add<rectangle>();
    volume_box->anchors.set_left(left_panel, anchors::left);
    volume_box->anchors.set_right(left_panel, anchors::right);
    volume_box->anchors.margins = 20;
    volume_box->y = 364;
    volume_box->height = 66;
    volume_box->radius = 10;
    volume_box->color = 0x121722;
    volume_box->border_width = 2;
    volume_box->border_color =
        BIND((volume_box->focus, f), color{f ? 0x4a9fffU : 0x333d4dU});

    auto volume = std::make_shared<int>(55);

    auto volume_label = volume_box->add<text>();
    volume_label->x = 14;
    volume_label->y = 10;
    volume_label->font.pixel_size = 13;
    volume_label->color = 0xaeb7c5;
    volume_label->value =
        "Volume: " + std::to_string(*volume) + "% - click, arrows to adjust";

    auto volume_track = volume_box->add<rectangle>();
    volume_track->x = 14;
    volume_track->y = 38;
    volume_track->width = 296;
    volume_track->height = 8;
    volume_track->radius = 4;
    volume_track->color = 0x10151d;

    auto volume_fill = volume_track->add<rectangle>();
    volume_fill->anchors.set_left(volume_track, anchors::left);
    volume_fill->anchors.set_top(volume_track, anchors::top);
    volume_fill->anchors.set_bottom(volume_track, anchors::bottom);
    volume_fill->radius = 4;
    volume_fill->color = 0x62d6a7;
    volume_fill->width = 296.0f * *volume / 100.0f;
    volume_fill->behavior_on(volume_fill->width, animator(180));

    auto volume_mouse = volume_box->add<mouse_area>();
    volume_mouse->anchors.fill(volume_box);
    volume_mouse->clicked.connect(
        [box = volume_box.get()] { box->focus = true; });

    volume_box->key_pressed.connect([volume, vl = volume_label.get(),
                                     vf = volume_fill.get()](key_event& ev) {
        if (ev.key != key_code::up && ev.key != key_code::down)
        {
            return;
        }
        *volume += ev.key == key_code::up ? 5 : -5;
        *volume = std::clamp(*volume, 0, 100);
        vl->value = "Volume: " + std::to_string(*volume) +
                    "% - click, arrows to adjust";
        vf->width = 296.0f * *volume / 100.0f;
        ev.accepted = true;
    });

    // ---- Right panel: searchable, virtually-scrolled playlist ---------

    auto right_panel = dashboard->add<rectangle>();
    right_panel->x = 404;
    right_panel->y = 64;
    right_panel->width = 576;
    right_panel->height = 480;
    right_panel->radius = 16;
    right_panel->color = 0x1a2230;

    auto search_box = right_panel->add<rectangle>();
    search_box->anchors.set_left(right_panel, anchors::left);
    search_box->anchors.set_right(right_panel, anchors::right);
    search_box->anchors.margins = 16;
    search_box->y = 16;
    search_box->height = 40;
    search_box->radius = 8;
    search_box->color = 0x121722;
    search_box->border_width = 1;
    search_box->border_color = 0x333d4d;

    auto search_edit = search_box->add<text_input>();
    search_edit->x = 12;
    search_edit->y = 10;
    search_edit->width = 400;
    search_edit->font.pixel_size = 15;
    search_edit->color = 0xffffff;

    auto search_hint = search_box->add<text>();
    search_hint->x = 12;
    search_hint->y = 11;
    search_hint->font.pixel_size = 15;
    search_hint->color = 0x5c6675;
    search_hint->value = "Filter tracks\xE2\x80\xA6";
    search_hint->visible = BIND((search_edit->text, v), v.empty());

    auto list_bg = right_panel->add<rectangle>();
    list_bg->anchors.set_top(search_box, anchors::bottom);
    list_bg->anchors.set_left(right_panel, anchors::left);
    list_bg->anchors.set_right(right_panel, anchors::right);
    list_bg->anchors.set_bottom(right_panel, anchors::bottom);
    list_bg->anchors.margins = 16;
    list_bg->radius = 10;
    list_bg->color = 0x121722;

    vector_model<std::string> playlist_model{all_tracks};

    auto playlist = list_bg->add<list_view<std::string>>();
    playlist->anchors.fill(list_bg);
    playlist->cell_size = 38;
    static constexpr color transparent{0, 0, 0, 0};
    playlist->set_delegate<rectangle>([&current_track](
                                          rectangle& r, property<int>&,
                                          property<std::string>& data) {
        r.height = 32;
        r.radius = 6;
        r.color = BIND((current_track, playing), (data, d),
                       playing == d ? color{0x28455e} : transparent);

        auto label = r.add<text>();
        label->x = 12;
        label->y = 8;
        label->font.pixel_size = 14;
        label->color = BIND((current_track, playing), (data, d),
                            playing == d ? color{0xffffff} : color{0xaeb7c5});
        label->value = BIND_EQ(data);

        auto click = r.add<mouse_area>();
        click->anchors.fill(click->parent);
        click->clicked.connect(
            [&current_track, &data] { current_track = *data; });
    });
    playlist->set_model(playlist_model);

    search_edit->text.value_changed().connect([&] {
        const auto needle = to_lower(*search_edit->text);
        if (needle.empty())
        {
            playlist_model.reset(all_tracks);
            return;
        }
        std::vector<std::string> filtered;
        for (const auto& track : all_tracks)
        {
            if (to_lower(track).find(needle) != std::string::npos)
            {
                filtered.push_back(track);
            }
        }
        playlist_model.reset(filtered);
    });

    auto showcase = add_api_showcase(*window.content_item, window);
    showcase->anchors.fill(window.content_item);
    showcase->visible = false;
    dashboard->visible = BIND((showcase->visible, showing), !showing);
    auto navigation = window.content_item->add<button>();
    navigation->x = 24;
    navigation->width = 210;
    navigation->height = 36;
    navigation->anchors.set_bottom(window.content_item, anchors::bottom);
    navigation->anchors.bottom_margin = 16;
    navigation->text =
        BIND((showcase->visible, showing),
             std::string(showing ? "Back to player" : "Open API showcase"));
    navigation->clicked +=
        [showcase]() mutable { showcase->visible = !*showcase->visible; };
    auto borders = window.content_item->add<button>();
    borders->x = 250;
    borders->width = 210;
    borders->height = 36;
    borders->anchors.set_bottom(window.content_item, anchors::bottom);
    borders->anchors.bottom_margin = 16;
    borders->text = "Restore window borders";
    borders->clicked +=
        [showcase]() mutable { restore_demo_borders(*showcase); };
    auto quit = window.content_item->add<button>();
    quit->width = 110;
    quit->height = 36;
    quit->anchors.set_right(window.content_item, anchors::right);
    quit->anchors.set_bottom(window.content_item, anchors::bottom);
    quit->anchors.margins = 16;
    quit->text = "Quit";
    quit->clicked += [&app] { app.quit(); };
    std::string snapshot;
    bool smoke = false;
    for (int argument = 1; argument < argc; ++argument)
    {
        const std::string option = argv[argument];
        if (option == "--showcase")
        {
            showcase->visible = true;
        }
        else if (option == "--smoke-test")
        {
            smoke = true;
            showcase->visible = true;
        }
        else if (option == "--snapshot" && argument + 1 < argc)
        {
            snapshot = argv[++argument];
            showcase->visible = true;
        }
        else if (option == "--tab" && argument + 1 < argc)
        {
            const char* value = argv[++argument];
            char* end = nullptr;
            const long page = std::strtol(value, &end, 10);
            if (end == value || *end || page < 0 || page > 4)
            {
                std::cerr << "--tab requires a number from 0 to 4\n";
                return 2;
            }
            select_api_showcase_page(*showcase, static_cast<int>(page));
            showcase->visible = true;
        }
        else
        {
            std::cerr << "Usage: circle-demo [--showcase] [--tab 0..4] "
                         "[--snapshot file.png] [--smoke-test]\n";
            return 2;
        }
    }
    if (smoke)
    {
        const bool passed = exercise_api_showcase(*showcase);
        std::cout << (passed ? "API showcase smoke test passed\n"
                             : "API showcase smoke test failed\n");
        return passed ? 0 : 1;
    }
    if (!snapshot.empty())
    {
        return save_demo_snapshot(window, snapshot) ? 0 : 1;
    }
    window.show();
    return app.exec();
}
