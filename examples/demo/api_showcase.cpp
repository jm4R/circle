#include "api_showcase.hpp"

#include <circle/behavior.hpp>
#include <circle/conical_gradient.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/scroll_indicator.hpp>
#include <circle/controls/slider.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/declarative.hpp>
#include <circle/drop_shadow.hpp>
#include <circle/grid_layout.hpp>
#include <circle/image.hpp>
#include <circle/list_view.hpp>
#include <circle/loader.hpp>
#include <circle/mouse_area.hpp>
#include <circle/opacity_mask.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/property_action.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/sequential_animation.hpp>
#include <circle/shader_effect.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <include/core/SkData.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkPixmap.h>
#include <include/encode/SkPngEncoder.h>
#include <stdexcept>
#include <string>

namespace {
using namespace circle;

tracking_ptr<text> caption(item& parent, std::string value, unit x, unit y,
                           int size = 14)
{
    auto result = parent.add<circle::text>();
    result->text = std::move(value);
    result->x = x;
    result->y = y;
    result->font.pixel_size = size;
    result->color = 0xe1e7ef;
    return result;
}

tracking_ptr<button> action(item& parent, std::string value, unit x, unit y,
                            unit width = 160)
{
    auto result = parent.add<button>();
    result->text = std::move(value);
    result->x = x;
    result->y = y;
    result->width = width;
    result->height = 34;
    return result;
}

tracking_ptr<combo_box> choices(item& parent, std::vector<std::string> values,
                                unit x, unit y, unit width = 210)
{
    auto result = parent.add<combo_box>();
    result->model = std::move(values);
    result->x = x;
    result->y = y;
    result->width = width;
    result->height = 34;
    result->current_index = 0;
    return result;
}

tracking_ptr<slider> range(item& parent, unit from, unit to, unit value, unit x,
                           unit y, unit width = 240)
{
    auto result = parent.add<slider>();
    result->from = from;
    result->to = to;
    result->value = value;
    result->x = x;
    result->y = y;
    result->width = width;
    result->height = 28;
    return result;
}

tracking_ptr<check_box> toggle(item& parent, std::string value, unit x, unit y,
                               bool checked = true)
{
    auto result = parent.add<check_box>();
    result->text = std::move(value);
    result->x = x;
    result->y = y;
    result->width = 260;
    result->height = 30;
    result->checked = checked;
    return result;
}

ptr<number_animation> motion(int duration)
{
    auto result = make_ptr<number_animation>();
    result->duration = duration;
    result->easing = easing::in_out_quad;
    return result;
}

COMPONENT(rectangle, badge_base)
{
    DECLARE(circle::text, title);
    BODY(badge_base)
    {
        obj.radius = 12;
        obj.color = 0x24645c;
        CHILD(circle::text, title)
        {
            obj.text = "Inherited DECLARE";
            obj.color = white;
            obj.font.pixel_size = 16;
            anchors.center_in(parent);
        }
    }
};

COMPONENT(badge_base, inherited_badge)
{
    BODY(inherited_badge)
    {
        CHILD(circle::text, title)
        {
            obj.text = "Derived BODY + base DECLARE";
        }
    }
};

class sample_image
{
public:
    sample_image()
    {
        const auto stamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        auto root = std::filesystem::temp_directory_path();
        for (int attempt = 0; attempt < 100; ++attempt)
        {
            auto candidate = root / ("circle-demo-" + std::to_string(stamp) +
                                     "-" + std::to_string(attempt));
            if (std::filesystem::create_directory(candidate))
            {
                directory_ = std::move(candidate);
                break;
            }
        }
        if (directory_.empty())
        {
            throw std::runtime_error("Cannot create demo image directory");
        }
        path = (directory_ / "pattern.bmp").string();
        // Bottom-up 24-bit BMP; the 96-pixel rows require no padding.
        std::ofstream output(path, std::ios::binary);
        const auto write = [&](unsigned value, int bytes) {
            for (int index = 0; index < bytes; ++index)
            {
                output.put(static_cast<char>(value >> (8 * index)));
            }
        };
        output << "BM";
        write(54 + 96 * 48 * 3, 4);
        write(0, 4);
        write(54, 4);
        write(40, 4);
        write(96, 4);
        write(48, 4);
        write(1, 2);
        write(24, 2);
        for (int index = 0; index < 6; ++index)
        {
            write(0, 4);
        }
        for (int y = 0; y < 48; ++y)
        {
            for (int x = 0; x < 96; ++x)
            {
                const bool stripe = (x / 12 + y / 12) % 2;
                output.put(static_cast<char>(stripe ? 225 : 70));
                output.put(static_cast<char>(60 + y * 3));
                output.put(static_cast<char>(40 + x * 2));
            }
        }
        if (!output)
        {
            throw std::runtime_error("Cannot write demo image");
        }
    }
    ~sample_image()
    {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(directory_, error);
    }
    std::string path;

private:
    std::filesystem::path directory_;
};

class showcase_page : public item
{
public:
    property<int> index;
};

class showcase_view : public item
{
public:
    showcase_view() = default;
    void initialize(circle::window& host)
    {
        host_ = &host;
        auto background = add<rectangle>();
        background->anchors.fill(item::tracking_from(this));
        background->color = 0x111923;
        auto heading = caption(*this, "Circle / API showcase", 24, 18, 24);
        auto drag = add<mouse_area>();
        drag->x = 20;
        drag->y = 8;
        drag->width = 650;
        drag->height = 44;
        drag->pressed_changed += [this](mouse_event&) {
            if (host_->borderless() && !native_move_)
            {
                host_->start_system_move();
            }
        };
        tabs_ = add<tab_bar>();
        tabs_->x = 24;
        tabs_->y = 62;
        tabs_->width = BIND((width, size), std::max(0.f, size - 48));
        tabs_->height = 40;
        const std::vector<std::string> names{
            "Text / Image", "Gestures / Animation", "Popup / Dialog",
            "List / Loader", "Effects / Window"};
        for (int index = 0; index < static_cast<int>(names.size()); ++index)
        {
            tabs_->add_tab(names[index]);
            auto page = add<showcase_page>();
            page->index = index;
            page->x = 24;
            page->y = 118;
            page->width = BIND((width, size), std::max(0.f, size - 48));
            page->height = BIND((height, size), std::max(0.f, size - 190));
            page->visible = BIND((tabs_->current_index, current),
                                 (page->index, index), current == index);
            pages_.push_back(page);
        }
        text_page(*pages_[0]);
        gestures_page(*pages_[1]);
        popup_page(*pages_[2]);
        list_page(*pages_[3]);
        effects_page(*pages_[4]);
        tabs_->current_index = 0;
        (void)heading;
    }

    void install_move_test()
    {
        auto self = item::tracking_from(this);
        native_move_ = host_->set_system_move_hit_test([self](point position) {
            return self && self->visible && self->host_->borderless() &&
                   position.y >= 0 && position.y < 52 && position.x >= 0 &&
                   position.x < 670;
        });
        window_status_->text =
            native_move_
                ? "SDL title-strip hit-test installed (including Wayland)."
                : "No SDL hit-test; title strip tries start_system_move().";
    }

    bool exercise()
    {
        for (int page = 0; page < 5; ++page)
        {
            tabs_->current_index = page;
            if (!host_->snapshot().read_pixels())
            {
                return false;
            }
        }
        tabs_->current_index = 1;
        pointer_event pointer;
        const auto position = gesture_area_->map_to_scene(20, 20);
        pointer.position = {position.first, position.second};
        pointer.button = mouse_button::left;
        const auto press = [&] {
            pointer.type = pointer_event_type::press;
            pointer.buttons = mouse_buttons::left;
            host_->send_pointer_event(pointer);
        };
        const auto release = [&] {
            pointer.type = pointer_event_type::release;
            pointer.buttons = mouse_buttons::none;
            host_->send_pointer_event(pointer);
        };
        press();
        host_->runtime_service().advance(std::chrono::milliseconds{800});
        release();
        press();
        release();
        pointer.click_count = 2;
        press();
        release();
        if (clicks_ != 1 || holds_ != 1 || doubles_ != 1)
        {
            return false;
        }
        sequence_->start();
        host_->runtime_service().advance(std::chrono::milliseconds{1600});
        if (sequence_->running || phase_ != "Finished")
        {
            return false;
        }
        zero_->start();
        if (!zero_->running)
        {
            return false;
        }
        zero_->stop();
        popup_->open();
        host_->runtime_service().advance(std::chrono::milliseconds{250});
        popup_->close();
        host_->runtime_service().advance(std::chrono::milliseconds{250});
        popup_->close();
        if (closes_ != 1 || popup_->visible)
        {
            return false;
        }
        custom_parts_->checked = true;
        dialog_->open();
        if (!host_->snapshot().read_pixels())
        {
            return false;
        }
        dialog_->accept();
        if (*dialog_->result != dialog::accepted_result)
        {
            return false;
        }
        custom_parts_->checked = false;
        rows_.insert(0, 99);
        host_->runtime_service().advance(std::chrono::milliseconds{300});
        list_->cell_size = 56;
        list_->content_y = 700;
        list_->width = 520;
        list_->content_y = 0;
        loader_->active = false;
        loader_->active = true;
        loader_->ensure_polished();
        tabs_->current_index = 4;
        host_->snapshot();
        const bool valid = image_->source_width == 96.f &&
                           shader_->status == shader_effect::compiled &&
                           loader_->status == loader::ready;
        tabs_->current_index = 0;
        return valid;
    }

    void select_page(int page)
    {
        tabs_->current_index = std::clamp(page, 0, 4);
        host_->runtime_service().advance(std::chrono::milliseconds{300});
    }

    void restore_borders()
    {
        host_->flags = *host_->flags & ~window_flags::frameless_window_hint;
        borders_->checked = host_->borderless();
    }

private:
    void text_page(item& page)
    {
        caption(page, "Text: Fit / alignment / style / case", 0, 0, 18);
        auto input = page.add<text_field>();
        input->x = 0;
        input->y = 38;
        input->width = 430;
        input->height = 36;
        input->text = "don't stop / żółw gęś";
        auto casing = choices(
            page, {"Mixed case", "UPPERCASE", "lowercase", "Capitalize"}, 0,
            86);
        auto style =
            choices(page, {"Normal", "Outline", "Raised", "Sunken"}, 220, 86);
        auto alignment =
            choices(page, {"Left / top", "Center", "Right / bottom"}, 0, 130);
        auto fit = toggle(page, "Fit requested 48 px font", 220, 130);
        auto sample = page.add<rectangle>();
        sample->x = 0;
        sample->y = 176;
        sample->width = 430;
        sample->height = 150;
        sample->color = 0x223242;
        sample->radius = 10;
        sample->clip = true;
        auto value = sample->add<circle::text>();
        value->anchors.fill(sample);
        value->font.pixel_size = 48;
        value->text = BIND_EQ(input->text);
        value->color = 0x70e0cb;
        value->font.capitalization =
            BIND((casing->current_index, index),
                 static_cast<font::capitalization_t>(index));
        value->style = BIND((style->current_index, index),
                            static_cast<text::style_t>(index));
        value->style_color = 0x050a12;
        value->font_size_mode = BIND((fit->checked, enabled),
                                     enabled ? text::fit : text::fixed_size);
        value->horizontal_alignment = BIND((alignment->current_index, index),
                                           index == 0   ? text::align_left
                                           : index == 1 ? text::align_hcenter
                                                        : text::align_right);
        value->vertical_alignment = BIND((alignment->current_index, index),
                                         index == 0   ? text::align_top
                                         : index == 1 ? text::align_vcenter
                                                      : text::align_bottom);
        caption(page, "Image: fill modes / alignment", 470, 0, 18);
        auto fill =
            choices(page,
                    {"Stretch", "PreserveAspectFit", "PreserveAspectCrop",
                     "Tile", "TileVertically", "TileHorizontally", "Pad"},
                    470, 38, 290);
        auto clip = toggle(page, "Clip image bounds", 470, 84);
        auto frame = page.add<rectangle>();
        frame->x = 470;
        frame->y = 132;
        frame->width = 300;
        frame->height = 170;
        frame->color = 0x223242;
        image_ = frame->add<circle::image>();
        image_->anchors.fill(frame);
        image_->source = asset_.path;
        image_->fill_mode = BIND((fill->current_index, index),
                                 static_cast<image::fill_mode_t>(index));
        image_->clip = BIND_EQ(clip->checked);
        image_->horizontal_alignment = BIND((alignment->current_index, index),
                                            index == 0   ? image::align_left
                                            : index == 1 ? image::align_hcenter
                                                         : image::align_right);
        image_->vertical_alignment = BIND((alignment->current_index, index),
                                          index == 0   ? image::align_top
                                          : index == 1 ? image::align_vcenter
                                                       : image::align_bottom);
        auto size = caption(page, "", 470, 314);
        size->text =
            BIND((image_->painted_width, w), (image_->painted_height, h),
                 "Painted: " + std::to_string(static_cast<int>(w)) + " x " +
                     std::to_string(static_cast<int>(h)));
        caption(page, "GridLayout: spans / preferred / fill", 0, 354, 18);
        auto first = page.add<grid_layout>();
        first->y = 392;
        first->width = 430;
        first->height = 100;
        first->columns = 2;
        auto second = page.add<grid_layout>();
        second->x = 470;
        second->y = 392;
        second->width = 430;
        second->height = 100;
        auto badge = first->add<inherited_badge>();
        badge->implicit_width = 270;
        badge->implicit_height = 40;
        badge->layout().column_span = 2;
        badge->layout().fill_width = true;
        badge->layout().minimum_width = 180;
        badge->layout().preferred_width = 270;
        badge->layout().maximum_width = 430;
        badge->layout().alignment = align_hcenter;
        auto fill_grid = toggle(page, "Fill available cell width", 0, 498);
        badge->layout().fill_width = BIND_EQ(fill_grid->checked);
        auto uniform =
            toggle(page, "Uniform grid cell widths", 470, 498, false);
        first->uniform_cell_widths = BIND_EQ(uniform->checked);
        auto swap = action(page, "Move badge between layouts", 470, 346, 260);
        swap->clicked += [first, second, badge]() mutable {
            if (badge->parent == first)
            {
                second->add(badge);
            }
            else
            {
                first->add(badge);
            }
        };
    }

    void gestures_page(item& page)
    {
        caption(
            page,
            "MouseArea: click, double click, hold, release and cancellation", 0,
            0, 18);
        auto accept_double = toggle(page, "Accept double-click", 0, 35);
        auto accept_hold = toggle(page, "Accept press-and-hold", 300, 35);
        auto pad = page.add<rectangle>();
        pad->y = 78;
        pad->width = 590;
        pad->height = 100;
        pad->color = 0x245269;
        pad->radius = 12;
        caption(*pad, "Click / double-click / hold here", 22, 24, 20);
        auto area = pad->add<mouse_area>();
        gesture_area_ = area;
        area->anchors.fill(pad);
        auto coordinates =
            caption(*pad, "Move here / scroll the wheel", 22, 66, 12);
        area->position_changed += [coordinates](mouse_event& event) mutable {
            coordinates->text =
                "Local: " + std::to_string(static_cast<int>(event.x)) + ", " +
                std::to_string(static_cast<int>(event.y));
        };
        auto log = caption(page, "No gesture yet", 0, 190);
        auto record = [this, log, count = std::make_shared<int>(0)](
                          const std::string& event) mutable {
            if (event == "clicked")
            {
                ++clicks_;
            }
            if (event == "double_clicked")
            {
                ++doubles_;
            }
            if (event == "press_and_hold")
            {
                ++holds_;
            }
            log->text = std::to_string(++*count) + " events; last: " + event +
                        "\nClicks: " + std::to_string(clicks_) +
                        " / doubles: " + std::to_string(doubles_) +
                        " / holds: " + std::to_string(holds_);
        };
        auto cancel = toggle(page, "Cancel during press", 640, 120, false);
        area->pressed_changed += [this, record, cancel](mouse_event&) mutable {
            record("pressed");
            if (cancel->checked)
            {
                host_->cancel_pointer_sequence();
            }
        };
        area->clicked += [record](mouse_event&) mutable { record("clicked"); };
        area->released +=
            [record](mouse_event&) mutable { record("released"); };
        area->double_clicked +=
            [record, accept_double](mouse_event& event) mutable {
                event.accepted = *accept_double->checked;
                record("double_clicked");
            };
        area->press_and_hold +=
            [record, accept_hold](mouse_event& event) mutable {
                event.accepted = *accept_hold->checked;
                record("press_and_hold");
            };
        area->canceled += [record]() mutable { record("canceled"); };
        area->wheel += [record](wheel_event&) mutable { record("wheel"); };
        auto button = action(page, "Button: click / hold", 640, 78, 260);
        button->released += [record]() mutable { record("Button.released"); };
        button->clicked += [record]() mutable { record("Button.clicked"); };
        button->press_and_hold +=
            [record]() mutable { record("Button.press_and_hold"); };
        button->canceled += [record]() mutable { record("Button.canceled"); };
        auto flat = toggle(page, "Flat button", 640, 158, false);
        auto highlighted = toggle(page, "Highlighted button", 640, 194, false);
        button->flat = BIND_EQ(flat->checked);
        button->highlighted = BIND_EQ(highlighted->checked);
        button->opacity =
            BIND((button->hovered, hovered), hovered ? .65f : 1.f);
        button->behavior_on(button->opacity, motion(600));
        auto& tip = button->attached<tool_tip_attached>();
        tip.text = "Delayed ToolTip survives animated owner redraws";
        tip.delay = 300;
        tip.timeout = 2200;
        tip.visible = BIND_EQ(button->hovered);
        caption(page,
                "SequentialAnimation -> PropertyAction -> ParallelAnimation -> "
                "return",
                0, 242, 18);
        auto track = page.add<rectangle>();
        track->y = 282;
        track->width = 900;
        track->height = 120;
        track->color = 0x223242;
        track->clip = true;
        auto square = track->add<rectangle>();
        square->x = 20;
        square->y = 20;
        square->width = square->height = 70;
        square->radius = 12;
        square->color = 0x68d5bd;
        sequence_ = make_ptr<sequential_animation>();
        auto started = sequence_->add<property_action<std::string>>(phase_);
        started->value = "Parallel x / opacity / scale";
        auto parallel = sequence_->add<parallel_animation>();
        for (auto target : {&item::x, &item::opacity, &item::scale})
        {
            auto animation =
                parallel->add<number_animation>(square.get()->*target);
            animation->to = target == &item::x         ? 760
                            : target == &item::opacity ? .3f
                                                       : 1.4f;
            animation->duration = 700;
        }
        auto returning = sequence_->add<property_action<std::string>>(phase_);
        returning->value = "Returning";
        auto back = sequence_->add<number_animation>(square->x);
        back->to = 20;
        back->duration = 700;
        auto done = sequence_->add<property_action<std::string>>(phase_);
        done->value = "Finished";
        auto start = action(page, "Start / restart", 0, 424);
        start->clicked += [this, square]() mutable {
            sequence_->stop();
            square->x = 20;
            square->opacity = square->scale = 1.f;
            sequence_->start();
        };
        auto stop = action(page, "Stop", 174, 424, 100);
        stop->clicked += [this] {
            sequence_->stop();
            phase_ = "Stopped";
        };
        zero_ = make_ptr<number_animation>(square->x);
        zero_->to = 900;
        zero_->loops = 0;
        auto skip = action(page, "Run loops = 0", 290, 424);
        skip->clicked += [this] {
            sequence_->stop();
            zero_->start();
            phase_ = "Zero loops: target unchanged";
        };
        auto phase = caption(page, "", 0, 474);
        phase->text = BIND_EQ(phase_);
        caption(page,
                "Opacity/scale use ordinary NumberAnimation; nonnumeric "
                "actions need no fake duration.",
                0, 502);
    }

    void popup_page(item& page)
    {
        caption(
            page,
            "Popup transitions preserve opacity bindings and override Behavior",
            0, 0, 18);
        auto modal = toggle(page, "Modal", 0, 36);
        auto dim = toggle(page, "Dim", 280, 36);
        auto enabled = toggle(page, "Enable enter / exit transitions", 560, 36);
        auto policy =
            choices(page,
                    {"Escape + press outside", "Release outside (modal)",
                     "Press outside parent", "Release outside parent",
                     "Escape only", "Manual close only"},
                    0, 84, 300);
        caption(page, "Bound popup opacity", 350, 80);
        auto opacity = range(page, .3f, 1.f, .9f, 350, 108, 400);
        popup_ = page.add<popup>();
        popup_->width = 330;
        popup_->height = 160;
        popup_->modal = BIND_EQ(modal->checked);
        popup_->dim = BIND_EQ(dim->checked);
        popup_->opacity = BIND_EQ(opacity->value);
        popup_->behavior_on(popup_->opacity, motion(220));
        popup_->close_policy =
            BIND((policy->current_index, index),
                 index == 0   ? unsigned(popup::close_on_escape |
                                       popup::close_on_press_outside)
                 : index == 1 ? unsigned(popup::close_on_release_outside)
                 : index == 2 ? unsigned(popup::close_on_press_outside_parent)
                 : index == 3 ? unsigned(popup::close_on_release_outside_parent)
                 : index == 4 ? unsigned(popup::close_on_escape)
                              : unsigned(popup::no_auto_close));
        enter_ = make_ptr<transition>();
        enter_->animate(&item::opacity, 0, {}, 220);
        enter_->animate(&item::scale, .8f, {}, 220);
        exit_ = make_ptr<transition>();
        exit_->animate(&item::opacity, {}, 0, 220);
        enter_->enabled = BIND_EQ(enabled->checked);
        exit_->enabled = BIND_EQ(enabled->checked);
        popup_->enter = enter_;
        popup_->exit = exit_;
        caption(*popup_,
                "Change the slider, close and reopen.\nThe binding remains "
                "attached.",
                18, 18);
        auto close = action(*popup_, "Close twice", 18, 90);
        close->clicked += [this] {
            popup_->close();
            popup_->close();
        };
        auto status = caption(page, "Closed notifications: 0", 0, 218);
        popup_->closed += [this, status]() mutable {
            status->text = "Closed notifications: " + std::to_string(++closes_);
        };
        auto open = action(page, "Open bound popup", 0, 160, 240);
        open->clicked += [this, open]() mutable { popup_->open_below(*open); };
        auto dialog = page.add<circle::dialog>();
        dialog_ = dialog;
        dialog->width = 430;
        dialog->height = 230;
        dialog->title = "Standard Dialog buttons";
        dialog->standard_buttons = dialog::ok | dialog::cancel | dialog::apply |
                                   dialog::reset_button | dialog::help;
        auto content = *dialog->content_item;
        caption(*content, "OK / Cancel close; Apply / Reset / Help emit roles.",
                8, 14);
        auto open_dialog = action(page, "Open standard Dialog", 0, 284, 240);
        open_dialog->clicked += [dialog, open_dialog]() mutable {
            dialog->open_below(*open_dialog);
        };
        custom_header_ = make_ptr<circle::text>();
        custom_header_->text = "Custom header";
        custom_header_->color = white;
        custom_header_->font.pixel_size = 20;
        custom_content_ = make_ptr<rectangle>();
        custom_content_->color = 0x294b5e;
        custom_content_->radius = 10;
        caption(*custom_content_, "Externally owned Dialog parts", 12, 12);
        custom_footer_ = make_ptr<dialog_button_box>();
        custom_footer_->standard_buttons =
            dialog_button_box::apply | dialog_button_box::close_button;
        custom_parts_ =
            toggle(page, "Custom header / content / footer", 350, 284, false);
        custom_parts_->width = 360;
        custom_parts_->checked.value_changed() +=
            [this, dialog, header = *dialog->header,
             content = *dialog->content_item,
             footer = *dialog->footer](bool enabled) mutable {
                dialog->header = enabled ? item_ptr{custom_header_} : header;
                dialog->content_item =
                    enabled ? item_ptr{custom_content_} : content;
                dialog->footer = enabled ? item_ptr{custom_footer_} : footer;
            };
        auto roles = caption(page, "Dialog role: none", 0, 332);
        dialog->accepted +=
            [roles]() mutable { roles->text = "Dialog.accepted"; };
        dialog->rejected +=
            [roles]() mutable { roles->text = "Dialog.rejected"; };
        dialog->applied +=
            [roles]() mutable { roles->text = "Dialog.applied"; };
        dialog->reset += [roles]() mutable { roles->text = "Dialog.reset"; };
        dialog->help_requested +=
            [roles]() mutable { roles->text = "Dialog.help_requested"; };
        auto box = page.add<dialog_button_box>();
        box->y = 380;
        box->width = 900;
        box->height = 42;
        box->standard_buttons = dialog_button_box::yes | dialog_button_box::no |
                                dialog_button_box::retry |
                                dialog_button_box::discard;
        box->clicked += [roles](abstract_button* button) mutable {
            roles->text = "DialogButtonBox.clicked: " + *button->text;
        };
        caption(page,
                "Release-outside policies require modal=true, matching Qt "
                "Quick Controls.",
                0, 460);
    }

    void list_page(item& page)
    {
        caption(page,
                "ListView: add_transition, displaced, recycling and live cell "
                "geometry",
                0, 0, 18);
        auto insert = action(page, "Insert at beginning", 0, 36, 190);
        auto remove = action(page, "Remove first", 204, 36, 160);
        auto cell = range(page, 32, 70, 44, 0, 90);
        auto opacity = range(page, .25f, 1, 1, 280, 90, 240);
        caption(page, "Cell size", 0, 74);
        caption(page, "Bound delegate opacity", 280, 74);
        list_ = page.add<list_view<int>>();
        list_->y = 132;
        list_->width = 520;
        list_->height = 370;
        list_->cell_size = BIND_EQ(cell->value);
        list_->clip = true;
        caption(page, "List width", 0, 522);
        auto width_control = range(page, 300, 520, 520, 100, 514, 300);
        list_->width = BIND_EQ(width_control->value);
        list_->set_delegate<rectangle>([opacity](rectangle& value,
                                                 property<int>& index,
                                                 property<int>& data) mutable {
            value.height = 36;
            value.radius = 6;
            value.color = 0x285868;
            value.opacity = BIND_EQ(opacity->value);
            value.scale = BIND((data, number), number % 2 ? .98f : 1.f);
            auto label = caption(value, "", 12, 9);
            label->text = BIND((index, row), (data, number),
                               "Row " + std::to_string(row) + " / value " +
                                   std::to_string(number));
        });
        for (int index = 0; index < 80; ++index)
        {
            rows_.append(index);
        }
        list_->set_model(rows_);
        add_ = make_ptr<transition>();
        add_->animate(&item::opacity, 0, {}, 240);
        add_->animate(&item::scale, .7f, {}, 240);
        displaced_ = make_ptr<transition>();
        displaced_->animate(&item::y, {}, {}, 240);
        list_->add_transition = add_;
        list_->displaced = displaced_;
        insert->clicked += [this] {
            rows_.insert(0, next_row_++);
            list_->content_y = 0;
        };
        remove->clicked += [this] {
            if (rows_.size())
            {
                rows_.remove(0);
            }
        };
        auto indicator = list_->add<scroll_indicator>();
        indicator->x = BIND((list_->width, width), width - 8);
        indicator->width = 8;
        indicator->height = BIND_EQ(list_->height);
        list_->attached<scroll_indicator_attached>().vertical = indicator;
        caption(page, "Loader + inherited COMPONENT / DECLARE", 560, 36, 17);
        auto active = toggle(page, "Loader active", 560, 78);
        auto async = toggle(page, "Defer creation to polish", 560, 114);
        loader_ = page.add<loader>();
        loader_->x = 560;
        loader_->y = 164;
        loader_->width = 350;
        loader_->height = 130;
        loader_->active = BIND_EQ(active->checked);
        loader_->asynchronous = BIND_EQ(async->checked);
        loader_->set_component<inherited_badge>();
        auto replace = action(page, "Replace factory", 560, 314, 220);
        replace->clicked += [this] {
            loader_->set_component<rectangle>([](rectangle& value) {
                value.color = 0x644c87;
                value.radius = 18;
                caption(value, "New native component factory", 16, 26);
            });
        };
        auto state = caption(page, "", 560, 364);
        state->text =
            BIND((loader_->status, status), (loader_->progress, progress),
                 "Loader status: " + std::to_string(status) + " / " +
                     std::to_string(static_cast<int>(progress * 100)) + "%");
        caption(
            page,
            "Scroll away and back; change opacity during "
            "transitions.\nBindings survive recycling and animation.\n\nStates "
            "are expressed with bindings; localization\ncan use the same "
            "pattern until catalog support lands.",
            560, 416);
    }

    void effects_page(item& page)
    {
        caption(page,
                "ConicalGradient / native SkSL ShaderEffect / DropShadow / "
                "OpacityMask",
                0, 0, 18);
        auto amount = range(page, 0, 1, .5f, 0, 38, 400);
        auto source = page.add<conical_gradient>();
        source->x = 0;
        source->y = 100;
        source->width = source->height = 180;
        source->gradient =
            gradient{gradient::vertical,
                     {{0, 0x53dbc0}, {.5f, 0xe8ac5b}, {1, 0x53dbc0}}};
        source->angle = BIND((amount->value, value), value * 360);
        caption(page, "ConicalGradient angle", 0, 296);
        shader_ = page.add<shader_effect>();
        shader_->x = 230;
        shader_->y = 100;
        shader_->width = shader_->height = 180;
        shader_->fragment_shader =
            std::string(CIRCLE_DEMO_ASSET_DIR) + "/ripple.sksl";
        shader_->set_sampler("source", source);
        shader_->bind_uniform("amount", amount->value);
        caption(page, "SkSL uniform + sampler", 230, 296);
        auto shadow_source = page.add<rectangle>();
        shadow_source->width = 170;
        shadow_source->height = 130;
        shadow_source->color = 0x70b7e8;
        shadow_source->radius = 28;
        shadow_source->opacity = 0;
        caption(*shadow_source, "Circle", 38, 42, 26);
        auto shadow = page.add<drop_shadow>();
        shadow->x = 465;
        shadow->y = 120;
        shadow->width = 170;
        shadow->height = 130;
        shadow->source = shadow_source;
        shadow->radius = 14;
        shadow->vertical_offset = 10;
        shadow->color = argb(0xb0000000);
        caption(page, "DropShadow source alpha", 455, 296);
        auto mask = page.add<rectangle>();
        mask->width = mask->height = 180;
        mask->radius = 90;
        mask->opacity = 0;
        auto masked = page.add<opacity_mask>();
        masked->x = 710;
        masked->y = 100;
        masked->width = masked->height = 180;
        masked->source = source;
        masked->mask_source = mask;
        auto invert = toggle(page, "Invert mask", 710, 292, false);
        masked->invert = BIND_EQ(invert->checked);
        auto diagnostics = caption(page, "", 0, 336);
        diagnostics->text = BIND((shader_->status, status), (shader_->log, log),
                                 "Shader status: " + std::to_string(status) +
                                     (log.empty() ? "" : " / " + log));
        auto borderless =
            toggle(page, "Borderless window", 0, 390, host_->borderless());
        borders_ = borderless;
        borderless->toggled += [this, borderless]() mutable {
            constexpr auto flag = window_flags::frameless_window_hint;
            const auto current = *host_->flags;
            host_->flags =
                *borderless->checked ? current | flag : current & ~flag;
            borderless->checked = host_->borderless();
        };
        window_status_ = caption(page, "Native move support", 0, 434);
        caption(page,
                "In borderless mode, drag the title strip above the tabs.\nThe "
                "native SDL hit-test supplies Wayland's seat/serial; other "
                "backends can use start_system_move().",
                0, 462);
    }

    circle::window* host_{};
    sample_image asset_;
    tracking_ptr<tab_bar> tabs_;
    tracking_ptr<mouse_area> gesture_area_;
    std::vector<item_ptr> pages_;
    tracking_ptr<image> image_;
    tracking_ptr<shader_effect> shader_;
    tracking_ptr<text> window_status_;
    tracking_ptr<check_box> borders_;
    tracking_ptr<popup> popup_;
    tracking_ptr<dialog> dialog_;
    tracking_ptr<check_box> custom_parts_;
    ptr<text> custom_header_;
    ptr<rectangle> custom_content_;
    ptr<dialog_button_box> custom_footer_;
    tracking_ptr<list_view<int>> list_;
    tracking_ptr<loader> loader_;
    vector_model<int> rows_;
    ptr<transition> enter_, exit_, add_, displaced_;
    ptr<sequential_animation> sequence_;
    ptr<number_animation> zero_;
    property<std::string> phase_{"Ready"};
    int closes_{}, next_row_{100};
    int clicks_{}, holds_{}, doubles_{};
    bool native_move_{};
};
} // namespace

circle::tracking_ptr<circle::item> add_api_showcase(circle::item& parent,
                                                    circle::window& host)
{
    auto view = parent.add<showcase_view>();
    view->initialize(host);
    view->install_move_test();
    return view;
}

bool exercise_api_showcase(circle::item& showcase)
{
    return dynamic_cast<showcase_view&>(showcase).exercise();
}

void restore_demo_borders(circle::item& showcase)
{
    dynamic_cast<showcase_view&>(showcase).restore_borders();
}

void select_api_showcase_page(circle::item& showcase, int page)
{
    dynamic_cast<showcase_view&>(showcase).select_page(page);
}

bool save_demo_snapshot(circle::window& host, const std::string& path)
{
    const auto pixels = host.snapshot().read_pixels();
    if (!pixels)
    {
        return false;
    }
    const SkPixmap pixmap{SkImageInfo::Make(pixels.width, pixels.height,
                                            kRGBA_8888_SkColorType,
                                            kPremul_SkAlphaType),
                          pixels.data.data(), pixels.row_bytes};
    const auto png = SkPngEncoder::Encode(pixmap, {});
    if (!png)
    {
        return false;
    }
    std::ofstream output(path, std::ios::binary);
    output.write(static_cast<const char*>(png->data()), png->size());
    return bool(output);
}
