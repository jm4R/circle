// A tabbed showcase of Circle's effects, shapes, behaviors and declarative
// panels/shadows and a grid form selectable with a TabBar
// instead of separate command-line flags. `--snapshot <path>` still renders
// the default (first) tab offscreen and writes it to a PNG, which
// docs/user-guide.md describes for comparing GPU and raster output.
#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/declarative.hpp>
#include <circle/glow.hpp>
#include <circle/grid_layout.hpp>
#include <circle/inner_shadow.hpp>
#include <circle/mouse_area.hpp>
#include <circle/multi_effect.hpp>
#include <circle/radial_gradient.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_glow.hpp>
#include <circle/rectangular_shadow.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/shader_effect_source.hpp>
#include <circle/shape.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>
#include <exception>
#include <include/core/SkData.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkPixmap.h>
#include <include/core/SkStream.h>
#include <include/encode/SkPngEncoder.h>
#include <iostream>
#include <string_view>

using namespace circle;

COMPONENT(rectangle, panel)
{
    property<std::string> label;

    DECLARE(rectangle, content_out);

    BODY(panel)
    {
        CHILD(rectangle, top)
        {
            top->width = BIND_EQ(parent->width);
            top->height = 40;
            top->color = argb(0xa0202030);
            top->radius_top_left = 30;
            top->radius_bottom_left = 0;
            top->radius_top_right = 6;

            CHILD(text, txt)
            {
                anchors.center_in(parent);
                txt->value = BIND_EQ(root->label);
                txt->color = white;
                txt->font.pixel_size = parent->radius_top_left;
            }

            CHILD(mouse_area, mouse)
            {
                anchors.fill(parent);
                mouse->clicked += [root]() mutable {
                    root->content_out->height =
                        root->content_out->height == 0.f ? 250 : 0;
                };
            }
        }

        CHILD(rectangle, content_out)
        {
            anchors.set_top(top, anchors::bottom);
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            content_out->color = 0x404040;
            content_out->height = 250;
            content_out->border_color = 0x505050;
            content_out->border_width = 2;
        }
    }
};

vector_model<std::string> g_items({"One", "Two", "Three", "Four", "Five"});

COMPONENT(rectangle, list_panel)
{
    BODY(list_panel)
    {
        obj.color = 0x303030;
        CHILD(row, list)
        {
            anchors.center_in(parent);
            obj.spacing = 30;

            CHILDREN(g_items, text)
            {
                obj.value = BIND_EQ(model);
                obj.color = 0xbbbbbb;
                obj.font.pixel_size = 32;
                obj.scale = 0.5f;
                obj.rotation = 90.f;
                obj.opacity = 0.2f;
            };
        }
    }
};

void populate_text_form(item& root)
{
    auto grid = root.add<grid_layout>();
    grid->anchors.fill(item::tracking_from(&root));
    grid->anchors.margins = 24;
    grid->columns = 2;
    grid->column_spacing = 20;
    grid->row_spacing = 16;

    for (int row = 0; row < 3; ++row)
    {
        auto caption = grid->add<label>();
        caption->value = "pole" + std::to_string(row + 1);
        caption->layout().row = row;
        caption->layout().column = 0;
        caption->layout().alignment = align_top;

        auto scroll = grid->add<scroll_area>();
        scroll->layout().row = row;
        scroll->layout().column = 1;
        scroll->layout().fill_width = true;
        scroll->layout().fill_height = true;
        scroll->layout().minimum_width = 200;
        scroll->layout().minimum_height = 120;

        auto area = scroll->add_content<text_area>();
        area->wrap_mode = text_edit::word_wrap;
        area->text = "Pierwsza linia przykladowego tekstu.\n"
                     "Druga linia zawiera dowolna notatke.\n"
                     "Trzecia linia czeka na edycje.\n"
                     "Czwarta linia opisuje kolejny pomysl.\n"
                     "Piata linia przypomina o przerwie.\n"
                     "Szosta linia to miejsce na szczegoly.\n"
                     "Siodma linia moze byc lista zadan.\n"
                     "Osma linia zawiera krotki komentarz.\n"
                     "Dziewiata linia jest prawie ostatnia.\n"
                     "Dziesiata linia konczy ten tekst.";
    }
}

void populate_effects(item& root)
{
    auto background = root.add<rectangle>();
    background->anchors.fill(item::tracking_from(&root));
    background->color = 0xf0f3f4;

    auto title = root.add<text>();
    title->x = 40;
    title->y = 20;
    title->value = "Circle";
    title->font.pixel_size = 24;
    title->color = 0x242a30;

    auto caption = [&](unit x, unit y, const char* value) {
        auto label = root.add<text>();
        label->x = x;
        label->y = y;
        label->font.pixel_size = 16;
        label->color = 0x4e5960;
        label->value = value;
    };
    auto text_effect = [&](unit x, const char* value, color ink) {
        auto label = root.add<text>();
        label->x = x;
        label->y = 92;
        label->font.pixel_size = 64;
        label->value = value;
        label->color = ink;
        label->opacity = 0.f;
        auto effect = root.add<multi_effect>();
        effect->anchors.fill(label);
        effect->source = label;
        return effect;
    };
    auto shadow = text_effect(60, "Circle", 0x258875);
    shadow->shadow_enabled = true;
    shadow->blur_max = 16;
    shadow->shadow_vertical_offset = 7;
    shadow->shadow_opacity = .6f;
    shadow->padding_rect = rect{0, 0, 0, 12};
    caption(60, 190, "Text / shadow");

    auto blur = text_effect(380, "Blur", 0xa53468);
    blur->blur_enabled = true;
    blur->blur_max = 16;
    blur->blur = .38f;
    caption(380, 190, "Text / blur");

    auto tint = text_effect(680, "Color", 0x278878);
    tint->colorization = .85f;
    tint->colorization_color = 0xe97a13;
    tint->brightness = .12f;
    caption(680, 190, "Text / colorization");

    for (int i = 0; i != 3; ++i)
    {
        const unit x = 70.f + i * 310.f;
        auto group = root.add<item>();
        group->x = x;
        group->y = 280;
        group->width = 190;
        group->height = 120;
        group->visible = false;
        auto square = group->add<rectangle>();
        square->width = square->height = 100;
        square->radius = 14;
        square->color = 0x28a493;
        auto disc = group->add<rectangle>();
        disc->x = 74;
        disc->y = 14;
        disc->width = disc->height = 100;
        disc->radius = 50;
        disc->color = 0xd44679;

        auto effect = root.add<multi_effect>();
        effect->source = group;
        effect->anchors.fill(group);
        if (i == 0)
        {
            effect->shadow_enabled = true;
            effect->blur_max = 14;
            effect->shadow_vertical_offset = 6;
            effect->shadow_opacity = .4f;
        }
        else if (i == 1)
        {
            group->layer.enabled = true;
            effect->saturation = -1.f;
        }
        else
        {
            auto mask = root.add<item>();
            mask->width = 190;
            mask->height = 120;
            mask->visible = false;
            mask->layer.enabled = true;
            auto hole = mask->add<rectangle>();
            hole->x = 35;
            hole->y = 8;
            hole->width = hole->height = 104;
            hole->radius = 52;
            effect->mask_enabled = true;
            effect->mask_source = mask;
            effect->mask_threshold_min = 0.5f;
            effect->mask_spread_at_min = 1.0f;
        }
        caption(x, 425,
                i == 0   ? "Group / shadow"
                : i == 1 ? "Shared layer / saturation"
                         : "Alpha mask");

        auto click = root.add<mouse_area>();
        click->anchors.fill(effect);
        click->clicked += [square]() mutable {
            square->color = *square->color == color{0x28a493} ? color{0xe3ad36}
                                                              : color{0x28a493};
        };
    }

    auto layered = root.add<text>();
    layered->x = 60;
    layered->y = 515;
    layered->value = "Layer effect";
    layered->font.pixel_size = 38;
    layered->color = 0x278878;
    layered->layer.enabled = true;
    auto attached = root.add<multi_effect>();
    attached->visible = false;
    attached->shadow_enabled = true;
    attached->blur_max = 12;
    attached->shadow_horizontal_offset = 3;
    attached->shadow_vertical_offset = 5;
    attached->shadow_opacity = .5f;
    layered->layer.effect = attached;

    auto inset_source = root.add<rectangle>();
    inset_source->x = 390;
    inset_source->y = 505;
    inset_source->width = 210;
    inset_source->height = 64;
    inset_source->radius = 18;
    inset_source->color = 0x31a795;
    inset_source->opacity = 0.f;
    auto inset = root.add<inner_shadow>();
    inset->anchors.fill(inset_source);
    inset->source = inset_source;
    inset->radius = 16;
    inset->spread = .35f;
    inset->horizontal_offset = 4;
    inset->vertical_offset = 5;
    inset->color = color{0, 45, 42, 180};
    caption(390, 582, "Inner shadow");

    auto glow_source = root.add<text>();
    glow_source->x = 640;
    glow_source->y = 520;
    glow_source->value = "Glow";
    glow_source->font.pixel_size = 38;
    glow_source->color = 0x278878;
    glow_source->opacity = 0.f;
    auto text_glow = root.add<glow>();
    text_glow->anchors.fill(glow_source);
    text_glow->source = glow_source;
    text_glow->radius = 12;
    text_glow->spread = .35f;
    text_glow->color = color{212, 70, 121, 210};
    caption(640, 582, "Glow");

    auto box_glow = root.add<rectangular_glow>();
    box_glow->x = 810;
    box_glow->y = 515;
    box_glow->width = 100;
    box_glow->height = 50;
    box_glow->glow_radius = 14;
    box_glow->spread = .25f;
    box_glow->corner_radius = 26;
    box_glow->color = color{40, 164, 147, 190};
    auto glow_box = root.add<rectangle>();
    glow_box->anchors.fill(box_glow);
    glow_box->radius = 12;
    glow_box->color = 0xf7f7f7;
    caption(800, 582, "Rectangular glow");
}

void populate_shapes(item& root)
{
    auto background = root.add<rectangle>();
    background->anchors.fill(item::tracking_from(&root));
    background->color = 0x171b26;

    auto title = root.add<text>();
    title->x = 40;
    title->y = 24;
    title->value = "QtQuick.Shapes-style value models";
    title->font.pixel_size = 26;
    title->color = 0xf2f5f7;

    auto caption = [&](unit x, const char* value) {
        auto label = root.add<text>();
        label->x = x;
        label->y = 390;
        label->value = value;
        label->font.pixel_size = 16;
        label->color = 0xaeb7c5;
    };

    shape_path heart_path{120, 55};
    heart_path.fill_color = 0xe64b72;
    heart_path.fill_gradient = gradient{
        gradient::vertical, {{0, 0xff8cab}, {1, 0xb51f4d}}};
    heart_path.stroke_color = 0xffd8e2;
    heart_path.stroke_width = 4;
    heart_path.cap_style = shape_path::round_cap;
    heart_path.join_style = shape_path::round_join;
    heart_path.add(path_angle_arc{85, 55, 35, 35, 0, -180, false})
        .add(path_line{120, 170})
        .add(path_line{190, 55})
        .add(path_angle_arc{155, 55, 35, 35, 0, -180, false});

    auto heart = root.add<shape>();
    heart->x = 40;
    heart->y = 130;
    heart->paths = std::vector{heart_path};
    caption(75, "PathAngleArc + PathLine");

    shape_path orbit_path;
    orbit_path.fill_color = argb(0);
    orbit_path.stroke_color = 0x58c9ef;
    orbit_path.stroke_width = 5;
    orbit_path.stroke_style = shape_path::dash_line;
    orbit_path.dash_pattern = {3, 2};
    orbit_path.add(path_angle_arc{110, 90, 90, 55, 0, 360, true});

    shape_path inner_orbit;
    inner_orbit.fill_color = argb(0);
    inner_orbit.stroke_color = 0xf6c85f;
    inner_orbit.stroke_width = 7;
    inner_orbit.cap_style = shape_path::round_cap;
    inner_orbit.add(path_angle_arc{110, 90, 58, 32, -35, 250, true});

    auto orbits = root.add<shape>();
    orbits->x = 355;
    orbits->y = 155;
    orbits->paths = std::vector{orbit_path, inner_orbit};
    caption(390, "Multiple ShapePaths / dash");

    shape_path relative_path{10, 20};
    relative_path.fill_color = argb(0);
    relative_path.stroke_color = 0x62d6a7;
    relative_path.stroke_width = 7;
    relative_path.cap_style = shape_path::round_cap;
    relative_path.join_style = shape_path::round_join;
    relative_path.add(path_line{0, 0, 55, 45})
        .add(path_line{0, 0, 55, -45})
        .add(path_line{0, 0, 55, 45})
        .add(path_line{0, 0, 55, -45});

    auto relative = root.add<shape>();
    relative->x = 675;
    relative->y = 205;
    relative->paths = std::vector{relative_path};
    caption(700, "Relative PathLine");

    auto radial_caption = [&](unit x, const char* value) {
        auto label = root.add<text>();
        label->x = x;
        label->y = 600;
        label->value = value;
        label->font.pixel_size = 16;
        label->color = 0xaeb7c5;
    };

    auto spot = root.add<radial_gradient>();
    spot->x = 40;
    spot->y = 440;
    spot->width = 240;
    spot->height = 140;
    spot->horizontal_radius = 110;
    spot->vertical_radius = 45;
    spot->angle = 20;
    spot->gradient = gradient{gradient::vertical,
                              {{0, 0xfff2b3}, {.5f, 0xf6c85f}, {1, 0x171b26}}};
    radial_caption(75, "RadialGradient / angle");

    auto masked_source = root.add<text>();
    masked_source->x = 355;
    masked_source->y = 470;
    masked_source->value = "Radial";
    masked_source->font.pixel_size = 72;
    masked_source->opacity = 0.f;
    auto masked = root.add<radial_gradient>();
    masked->anchors.fill(masked_source);
    masked->source = masked_source;
    masked->horizontal_offset = -40;
    masked->gradient = gradient{
        gradient::vertical, {{0, 0x58c9ef}, {.6f, 0x62d6a7}, {1, 0xe64b72}}};
    radial_caption(390, "RadialGradient / source");
}

void populate_behaviors(item& root)
{
    auto background = root.add<rectangle>();
    background->anchors.fill(item::tracking_from(&root));
    background->color = 0x171b26;

    auto title = root.add<text>();
    title->x = 40;
    title->y = 24;
    title->value = "Behavior: click anywhere to change the target";
    title->font.pixel_size = 24;
    title->color = 0xf2f5f7;

    auto direct = root.add<rectangle>();
    direct->x = 60;
    direct->y = 140;
    direct->width = 180;
    direct->height = 80;
    direct->radius = 12;
    direct->color = 0xe64b72;
    auto direct_animation = make_ptr<number_animation>();
    direct_animation->duration = 700;
    direct_animation->easing = easing::out_bounce;
    direct->behavior_on(direct->width, std::move(direct_animation));

    // A hidden source item supplies an independent, non-animated target.
    auto source = root.add<item>();
    source->width = 180;
    source->visible = false;
    auto bound = root.add<rectangle>();
    bound->x = 60;
    bound->y = 340;
    bound->height = 80;
    bound->radius = 12;
    bound->color = 0x58c9ef;
    bound->width = BIND_EQ(source->width);
    auto bound_animation = make_ptr<number_animation>();
    bound_animation->duration = 1200;
    bound->behavior_on(bound->width, std::move(bound_animation));

    auto label = root.add<text>();
    label->x = 60;
    label->y = 100;
    label->value = "Direct assignment / 700 ms";
    label->color = 0xaeb7c5;
    auto binding_label = root.add<text>();
    binding_label->x = 60;
    binding_label->y = 300;
    binding_label->value = "Binding preserved / 1200 ms";
    binding_label->color = 0xaeb7c5;
    auto hint = root.add<text>();
    hint->x = 60;
    hint->y = 480;
    hint->value =
        "Click again during animation to retarget from the current width.";
    hint->color = 0xaeb7c5;

    auto click = root.add<mouse_area>();
    click->anchors.fill(item::tracking_from(&root));
    click->clicked += [direct, source, expanded = false]() mutable {
        expanded = !expanded;
        const unit goal = expanded ? 800.f : 180.f;
        direct->width = goal;
        source->width = goal;
    };
}

void populate_panels_and_shadows(item& root)
{
    auto background = root.add<rectangle>();
    background->anchors.fill(item::tracking_from(&root));
    background->color = 0xf0f3f4;

    auto header = root.add<panel>();
    header->x = 0;
    header->y = 0;
    header->width = 800;
    header->label = "MONDAY";

    auto rotated = root.add<list_panel>();
    rotated->x = 400;
    rotated->y = 0;
    rotated->height = 200;
    rotated->radius = 10;
    rotated->z = 2;

    auto rotated_shadow = root.add<rectangular_shadow>();
    rotated_shadow->anchors.fill(rotated);
    rotated_shadow->radius = BIND_EQ(rotated->radius);
    rotated_shadow->blur = 24;
    rotated_shadow->spread = 4;
    rotated_shadow->offset_y = 8;
    rotated_shadow->color = argb(0x70000000);
    rotated_shadow->z = 1;

    auto add_shadow_card = [&](unit x, unit y, unit blur, unit spread,
                               unit offset_y, const std::string& value) {
        auto shadow = root.add<rectangular_shadow>();
        shadow->x = x;
        shadow->y = y;
        shadow->width = 120;
        shadow->height = 52;
        shadow->radius = 12;
        shadow->blur = blur;
        shadow->spread = spread;
        shadow->offset_y = offset_y;
        shadow->color = argb(0x65000000);
        shadow->z = 3;

        auto card = root.add<rectangle>();
        card->x = x;
        card->y = y;
        card->width = 120;
        card->height = 52;
        card->radius = 12;
        card->color = 0xf7f7f7;
        card->border_color = 0xd6d6d6;
        card->border_width = 1;
        card->z = 4;

        auto label = card->add<text>();
        label->anchors.center_in(card);
        label->value = value;
        label->color = 0x202020;
        label->font.pixel_size = 14;
    };

    add_shadow_card(36, 312, 10, 0, 4, "small");
    add_shadow_card(184, 312, 24, 3, 8, "soft");
    add_shadow_card(332, 312, 36, 8, 14, "spread");
}

COMPONENT(item, showcase)
{
    DECLARE(tab_bar, tabs);

    BODY(showcase)
    {
        CHILD(rectangle, chrome)
        {
            anchors.fill(parent);
            obj.color = 0x11151c;
        }

        CHILD(tab_bar, tabs)
        {
            anchors.set_top(parent, anchors::top);
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            obj.add_tab("Pola tekstowe");
            obj.add_tab("Effects");
            obj.add_tab("Shapes");
            obj.add_tab("Behaviors");
            obj.add_tab("Panels && Shadows");
        }

        CHILD(item, page_host)
        {
            anchors.set_top(root->tabs, anchors::bottom);
            anchors.set_left(parent, anchors::left);
            anchors.set_right(parent, anchors::right);
            anchors.set_bottom(parent, anchors::bottom);
            obj.clip = true;

            CHILD(item, text_form_page)
            {
                anchors.fill(parent);
                obj.visible = BIND((root->tabs->current_index, i), i == 0);
                populate_text_form(obj);
            }
            CHILD(item, effects_page)
            {
                anchors.fill(parent);
                obj.visible = BIND((root->tabs->current_index, i), i == 1);
                populate_effects(obj);
            }
            CHILD(item, shapes_page)
            {
                anchors.fill(parent);
                obj.visible = BIND((root->tabs->current_index, i), i == 2);
                populate_shapes(obj);
            }
            CHILD(item, behaviors_page)
            {
                anchors.fill(parent);
                obj.visible = BIND((root->tabs->current_index, i), i == 3);
                populate_behaviors(obj);
            }
            CHILD(item, panels_page)
            {
                anchors.fill(parent);
                obj.visible = BIND((root->tabs->current_index, i), i == 4);
                populate_panels_and_shadows(obj);
            }
        }
    }
};

int main(int argc, char* args[])
try
{
    application app;
    window window{1000, 680};
    window.theme = dark_theme();

    auto view = window.content_item->add<showcase>();
    view->anchors.fill(view->parent);

    if (argc == 3 && std::string_view(args[1]) == "--snapshot")
    {
        const auto texture = window.snapshot();
        if (!texture)
        {
            return 1;
        }
        const auto pixels = texture.read_pixels();
        const auto info =
            SkImageInfo::Make(pixels.width, pixels.height,
                              kRGBA_8888_SkColorType, kPremul_SkAlphaType);
        const SkPixmap pixmap(info, pixels.data.data(), pixels.row_bytes);
        const auto png = SkPngEncoder::Encode(pixmap, {});
        SkFILEWStream output(args[2]);
        if (!png || !output.isValid() ||
            !output.write(png->data(), png->size()))
        {
            return 1;
        }
        return 0;
    }
    window.show();
    app.exec();
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << "Circle: " << error.what() << '\n';
    return 1;
}
