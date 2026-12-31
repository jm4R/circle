#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <string>
#include <vector>

// Reference values measured with Qt Quick 6.10; the text expectations are
// expressed through baseline_offset because fonts differ.

namespace {
circle::item_ptr box(circle::item& parent, circle::unit height,
                     circle::unit baseline)
{
    auto result = parent.add<circle::item>();
    result->implicit_width = 10;
    result->implicit_height = height;
    result->baseline_offset = baseline;
    result->layout().alignment = circle::align_baseline;
    return result;
}

circle::unit scene_baseline(const circle::item& value)
{
    return *value.y + *value.baseline_offset;
}
} // namespace

TEST_CASE("text reports the baseline of its first line")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 200, 200};
    auto text = scene.content_item()->add<circle::text>();
    text->font.pixel_size = 20;
    text->text = "a\nb";
    const auto ascent = *text->baseline_offset;
    const auto text_height = *text->implicit_height;
    REQUIRE(ascent > 10);
    REQUIRE(ascent < text_height / 2);

    text->height = 100;
    REQUIRE(*text->baseline_offset == ascent);
    text->vertical_alignment = circle::text::align_bottom;
    REQUIRE(*text->baseline_offset == Approx(100 - text_height + ascent));
    text->height = 120;
    REQUIRE(*text->baseline_offset == Approx(120 - text_height + ascent));
    text->vertical_alignment = circle::text::align_vcenter;
    REQUIRE(*text->baseline_offset == Approx((120 - text_height) / 2 + ascent));
    text->vertical_alignment = circle::text::align_top;
    text->font.pixel_size = 40;
    REQUIRE(*text->baseline_offset == Approx(2 * ascent).margin(1));
    text->text = "";
    REQUIRE(*text->baseline_offset == Approx(2 * ascent).margin(1));
}

TEST_CASE("text editors report the baseline of their first line")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 200, 200};
    auto input = scene.content_item()->add<circle::text_input>();
    auto edit = scene.content_item()->add<circle::text_edit>();
    input->font.pixel_size = 20;
    edit->font.pixel_size = 20;
    edit->text = "a\nb";
    const auto ascent = *input->baseline_offset;
    REQUIRE(ascent > 10);
    REQUIRE(*edit->baseline_offset == ascent);

    input->top_padding = 5;
    edit->top_padding = 5;
    REQUIRE(*input->baseline_offset == ascent + 5);
    REQUIRE(*edit->baseline_offset == ascent + 5);
    input->height = 60;
    input->vertical_alignment = circle::text_input::align_vcenter;
    REQUIRE(*input->baseline_offset ==
            Approx(5 + (55 - *input->content_height) / 2 + ascent));
    edit->height = 100;
    edit->vertical_alignment = circle::text_edit::align_vcenter;
    REQUIRE(*edit->baseline_offset ==
            Approx(5 + (95 - *edit->content_height) / 2 + ascent));
}

TEST_CASE("controls report the baseline of their label")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 300, 300};
    auto& content = *scene.content_item();
    auto label = content.add<circle::label>();
    const auto centered = [&](circle::unit height) {
        return Approx((height - *label->implicit_height) / 2 +
                      *label->baseline_offset);
    };
    auto button = content.add<circle::button>();
    button->text = "Button";
    auto check = content.add<circle::check_box>();
    check->text = "Check";
    auto combo = content.add<circle::combo_box>();
    combo->model = std::vector<std::string>{"a"};
    auto spin = content.add<circle::spin_box>();
    auto field = content.add<circle::text_field>();
    REQUIRE(*button->baseline_offset == centered(*button->height));
    REQUIRE(*check->baseline_offset == centered(*check->height));
    REQUIRE(*combo->baseline_offset == centered(*combo->height));
    REQUIRE(*spin->baseline_offset == centered(*spin->height));
    REQUIRE(*field->baseline_offset == centered(*field->height));

    button->height = 100;
    combo->height = 100;
    spin->height = 100;
    REQUIRE(*button->baseline_offset == centered(100));
    REQUIRE(*combo->baseline_offset == centered(100));
    REQUIRE(*spin->baseline_offset == centered(100));

    button->baseline_offset = 3;
    button->height = 50;
    REQUIRE(*button->baseline_offset == 3);
}

TEST_CASE("baseline anchors")
{
    auto self = circle::make_ptr<circle::item>();
    self->width = self->height = 100;
    self->baseline_offset = 30;

    auto on_center = self->add<circle::item>();
    on_center->height = 20;
    on_center->baseline_offset = 4;
    on_center->anchors.baseline_offset = 2;
    on_center->anchors.set_baseline(self, circle::anchors::vertical_center);
    REQUIRE(*on_center->y == 48);

    auto on_baseline = self->add<circle::item>();
    on_baseline->height = 20;
    on_baseline->baseline_offset = 10;
    on_baseline->anchors.set(circle::anchors::baseline, self,
                             circle::anchors::baseline);
    REQUIRE(*on_baseline->y == 20);
    auto below = self->add<circle::item>();
    below->height = 20;
    below->anchors.set_top(on_baseline, circle::anchors::baseline);
    REQUIRE(*below->y == 30);

    self->baseline_offset = 50;
    REQUIRE(*on_baseline->y == 40);
    REQUIRE(*below->y == 50);
    on_baseline->baseline_offset = 15;
    REQUIRE(*on_baseline->y == 35);
    REQUIRE(*below->y == 50);

    on_baseline->anchors.set_top(self, circle::anchors::top);
    REQUIRE(*on_baseline->y == 35);
    below->anchors.set_baseline(self, circle::anchors::baseline);
    REQUIRE(*below->y == 50);

    on_baseline->anchors.clear_vertical();
    self->baseline_offset = 60;
    on_baseline->baseline_offset = 1;
    REQUIRE(*on_baseline->y == 35);
}

TEST_CASE("center offsets move centered items")
{
    auto panel = circle::make_ptr<circle::item>();
    panel->width = panel->height = 100;
    auto centered = panel->add<circle::item>();
    centered->width = 10;
    centered->height = 20;
    centered->anchors.margins = 9;
    centered->anchors.center_in(panel);
    centered->anchors.horizontal_center_offset = 7;
    centered->anchors.vertical_center_offset = -3;
    REQUIRE(*centered->x == 52);
    REQUIRE(*centered->y == 37);

    auto stretched = panel->add<circle::item>();
    stretched->anchors.left_margin = 10;
    stretched->anchors.horizontal_center_offset = 5;
    stretched->anchors.set_left(panel, circle::anchors::left);
    stretched->anchors.set_horizontal_center(
        panel, circle::anchors::horizontal_center);
    REQUIRE(*stretched->x == 10);
    REQUIRE(*stretched->width == 90);
}

TEST_CASE("row_layout aligns baselines and grows to fit them")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 300, 300};
    auto row = scene.content_item()->add<circle::row_layout>();
    row->spacing = 0;
    auto high = box(*row, 40, 10);
    auto low = box(*row, 40, 35);
    row->ensure_polished();
    REQUIRE(*row->implicit_height == 65);
    REQUIRE(*high->y == 25);
    REQUIRE(*low->y == 0);

    low->baseline_offset = 20;
    row->ensure_polished();
    REQUIRE(*row->implicit_height == 50);
    REQUIRE(*high->y == 10);
}

TEST_CASE("row_layout centers the baseline group in a higher row")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 300, 300};
    auto row = scene.content_item()->add<circle::row_layout>();
    row->spacing = 0;
    row->height = 80;
    auto filling = box(*row, 20, 5);
    filling->layout().fill_height = true;
    auto plain = box(*row, 20, 15);
    auto with_margins = box(*row, 20, 15);
    with_margins->layout().top_margin = 9;
    with_margins->layout().bottom_margin = 4;
    row->ensure_polished();
    REQUIRE(*filling->y == 33.5f);
    REQUIRE(*filling->height == 0);
    REQUIRE(*plain->y == 23.5f);
    REQUIRE(*with_margins->y == 32.5f);
}

TEST_CASE("grid_layout aligns baselines within each row")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 300, 300};
    auto grid = scene.content_item()->add<circle::grid_layout>();
    grid->columns = 2;
    grid->row_spacing = 0;
    auto high = box(*grid, 40, 10);
    auto low = box(*grid, 40, 35);
    auto second = box(*grid, 20, 20);
    grid->ensure_polished();
    REQUIRE(*grid->implicit_height == 85);
    REQUIRE(*high->y == 25);
    REQUIRE(*low->y == 0);
    REQUIRE(*second->y == 65);
}

TEST_CASE("row_layout lines up text of different sizes and controls")
{
    circle::runtime runtime;
    circle::scene scene{runtime, 600, 300};
    auto row = scene.content_item()->add<circle::row_layout>();
    auto big = row->add<circle::text>();
    big->text = "Big";
    big->font.pixel_size = 40;
    auto small = row->add<circle::text>();
    small->text = "small";
    small->font.pixel_size = 12;
    auto field = row->add<circle::text_field>();
    auto button = row->add<circle::button>();
    button->text = "Button";
    button->layout().preferred_height = 60;
    for (circle::item* value : {static_cast<circle::item*>(big.get()),
                                static_cast<circle::item*>(small.get()),
                                static_cast<circle::item*>(field.get()),
                                static_cast<circle::item*>(button.get())})
    {
        value->layout().alignment = circle::align_baseline;
    }
    row->ensure_polished();
    // The height given to the button moved its baseline.
    row->ensure_polished();
    REQUIRE(*button->height == 60);
    const auto baseline = Approx(scene_baseline(*big)).margin(0.01);
    REQUIRE(scene_baseline(*small) == baseline);
    REQUIRE(scene_baseline(*field) == baseline);
    REQUIRE(scene_baseline(*button) == baseline);
}
