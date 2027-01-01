#include <circle/experimental/markdown_view.hpp>

#include <circle/accessibility.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/theme.hpp>
#include <circle/utils/utf8.hpp>

#include "private/accessible_delegate.hpp"
#include "private/gfx.hpp"
#include "private/markdown_layout.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>
#include <include/core/SkRRect.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace circle::experimental {

namespace {

constexpr const char* default_code_font =
#if defined(_WIN32)
    "Consolas";
#elif defined(__APPLE__)
    "Menlo";
#else
    "monospace";
#endif

bool is_word_at(const std::string& text, std::size_t byte)
{
    return utf8::is_word_codepoint(utf8::decode_codepoint(text, byte));
}

std::size_t word_start(const std::string& text, std::size_t byte)
{
    while (byte > 0 && is_word_at(text, utf8::prev_codepoint(text, byte)))
    {
        byte = utf8::prev_codepoint(text, byte);
    }
    return byte;
}

std::size_t word_end(const std::string& text, std::size_t byte)
{
    while (byte < text.size() && is_word_at(text, byte))
    {
        byte = utf8::next_codepoint(text, byte);
    }
    return byte;
}

color ink_color(detail::markdown_ink ink, const markdown_view& view,
                const theme& palette)
{
    using detail::markdown_ink;
    switch (ink)
    {
    case markdown_ink::normal:
        break;
    case markdown_ink::muted:
        return palette.foreground_muted;
    case markdown_ink::link:
        return *view.link_color;
    case markdown_ink::border:
        return palette.border;
    case markdown_ink::code_background:
    case markdown_ink::header_background:
    {
        // A tint, because the view may lie on any surface of the theme.
        auto tint = palette.foreground;
        tint.a = ink == markdown_ink::code_background ? 20 : 12;
        return tint;
    }
    case markdown_ink::accent:
        return palette.accent;
    case markdown_ink::on_accent:
        return palette.foreground_on_accent;
    }
    return *view.color;
}

void draw_box(SkCanvas& canvas, const detail::markdown_box& box, SkPaint paint)
{
    if (box.check)
    {
        const auto at = [&](float x, float y) {
            return SkPoint{box.bounds.fLeft + x * box.bounds.width(),
                           box.bounds.fTop + y * box.bounds.height()};
        };
        SkPathBuilder path;
        path.moveTo(at(0.24f, 0.52f));
        path.lineTo(at(0.43f, 0.71f));
        path.lineTo(at(0.77f, 0.31f));
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(box.bounds.width() * 0.12f);
        canvas.drawPath(path.detach(), paint);
        return;
    }
    if (box.stroke > 0)
    {
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeWidth(box.stroke);
    }
    canvas.drawRRect(SkRRect::MakeRectXY(box.bounds, box.radius, box.radius),
                     paint);
}

void draw_piece(SkCanvas& canvas, const detail::markdown_text_piece& piece,
                bool underline, const SkPaint& paint)
{
    if (piece.blob)
    {
        canvas.drawTextBlob(piece.blob, piece.x, piece.baseline, paint);
    }
    const float ascent = piece.baseline - piece.bounds.fTop;
    const float thickness = std::max(1.f, std::round(ascent / 14));
    const auto line = [&](float y) {
        canvas.drawRect(SkRect::MakeXYWH(piece.bounds.fLeft, std::round(y),
                                         piece.bounds.width(), thickness),
                        paint);
    };
    if (underline)
    {
        line(piece.baseline + thickness);
    }
    if (piece.strikeout)
    {
        line(piece.baseline - ascent * 0.3f);
    }
}

} // namespace

markdown_view::markdown_view()
    : layout_{std::make_unique<detail::markdown_layout>()},
      taps_{make_ptr<tap_handler>(*this)}
{
    code_font_family = default_code_font;
    const auto palette = light_theme();
    themed_color_.apply(palette.foreground);
    themed_link_color_.apply(palette.accent);
    themed_selection_color_.apply(palette.selection);
    themed_pixel_size_.apply(palette.control_font_size);

    const auto update = [this] { update_document(); };
    text.value_changed() += update;
    font.value_changed += update;
    code_font_family.value_changed() += update;
    width.value_changed() += [this] { update_width(); };
    enabled.value_changed() += [this] { cancel_pointer_state(); };
    redraw_on(color, link_color, selection_color);
    select_by_mouse.value_changed() += [this] {
        selecting_ = false;
        update_cursor_shape();
    };
    update_cursor_shape();
    active_focus.value_changed() += [this](bool focused) {
        if (!focused && !persistent_selection && !selection_held_by_menu_)
        {
            deselect();
        }
    };
    key_pressed.connect_own([this](key_event& ev) { handle_key(ev); });
    taps_->tapped += [this](const handler_point& point, mouse_button) {
        // After a press that selects by mouse, a selection comes from dragging
        // or from a second click.
        const auto link = has_selection() && press_selects_
                              ? std::string{}
                              : link_at(point.position.x, point.position.y);
        if (!link.empty())
        {
            link_activated(link);
        }
    };
    taps_->long_pressed += [this] {
        if (touched_)
        {
            const auto point = *taps_->point;
            open_context_menu(point.scene_position, true);
        }
    };
}

markdown_view::~markdown_view() = default;

void markdown_view::update_document()
{
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    if (!owner)
    {
        return;
    }
    const auto fonts = [&](const detail::markdown_font_request& request) {
        circle::font wanted;
        wanted.family = request.code ? *code_font_family : *font.family;
        wanted.weight = *font.weight;
        wanted.bold = request.bold || *font.bold;
        wanted.italic = request.italic || *font.italic;
        wanted.point_size = *font.point_size;
        wanted.pixel_size = *font.pixel_size;
        auto context = owner->fonts().get(wanted);
        context.size *= request.scale;
        return detail::make_sk_font(context);
    };
    const auto previous_text = layout_->text();
    layout_->set_document(detail::parse_markdown(*text), fonts);
    if (layout_->text() != previous_text)
    {
        selecting_ = false;
        anchor_ = cursor_ = 0;
    }
    arranged_width_ = -1;
    implicit_width = std::ceil(layout_->natural_width());
    update_width();
    const auto self = item::tracking_from(this);
    length.set(utf8::utf16_length(layout_->text()));
    if (self)
    {
        set_selection(anchor_, cursor_);
    }
    if (self)
    {
        set_hovered_link(-1);
    }
}

void markdown_view::update_width()
{
    // A height that depends on the width may change the width again, as with a
    // scroll bar. The limit guards against a size that never settles.
    constexpr int maximum_passes = 5;
    if (updating_)
    {
        return;
    }
    updating_ = true;
    for (int pass = 0; pass < maximum_passes && arranged_width_ != *width;
         ++pass)
    {
        arranged_width_ = *width;
        layout_->set_width(arranged_width_);
        implicit_height = std::ceil(layout_->height());
    }
    updating_ = false;
    redraw();
}

void markdown_view::draw(gfx::context ctx)
{
    if (!ctx.canvas)
    {
        return;
    }
    const auto palette = resolved_theme();
    const auto clip = ctx.canvas->getLocalClipBounds();
    const auto& sections = layout_->sections();
    const auto paint_with = [&](detail::markdown_ink ink) {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(
            detail::sk_color(ink_color(ink, *this, palette), ctx.opacity));
        return paint;
    };
    const auto first = std::partition_point(
        sections.begin(), sections.end(),
        [&](const auto& value) { return value.bottom < clip.fTop; });
    for (auto section = first;
         section != sections.end() && section->top <= clip.fBottom; ++section)
    {
        for (const auto& box : section->boxes)
        {
            if (box.bounds.makeOutset(1, 1).intersects(clip))
            {
                draw_box(*ctx.canvas, box, paint_with(box.ink));
            }
        }
        for (const auto& area :
             layout_->selection(*section, std::min(anchor_, cursor_),
                                std::max(anchor_, cursor_)))
        {
            SkPaint paint;
            paint.setColor(detail::sk_color(*selection_color, ctx.opacity));
            ctx.canvas->drawRect(area, paint);
        }
        for (const auto& piece : section->texts)
        {
            // Glyphs may reach over their advance and height.
            const float reach = piece.bounds.height();
            if (piece.bounds.makeOutset(reach, reach).intersects(clip))
            {
                draw_piece(*ctx.canvas, piece,
                           piece.link >= 0 && piece.link == hovered_index_,
                           paint_with(piece.ink));
            }
        }
    }
}

void markdown_view::on_theme_changed()
{
    const auto palette = resolved_theme();
    themed_color_.apply(palette.foreground);
    themed_link_color_.apply(palette.accent);
    themed_selection_color_.apply(palette.selection);
    themed_pixel_size_.apply(palette.control_font_size);
    themed_font_family_.apply(palette.control_font_family);
    themed_font_weight_.apply(palette.control_font_weight);
    redraw();
}

void markdown_view::on_hover(bool inside)
{
    if (!inside)
    {
        set_hovered_link(-1);
    }
}

void markdown_view::cancel_pointer_state()
{
    selecting_ = false;
    set_hovered_link(-1);
}

void markdown_view::on_event(event& ev)
{
    if (ev.type == event_type::pointer && enabled)
    {
        handle_pointer(ev.pointer);
    }
}

void markdown_view::handle_pointer(pointer_event& ev)
{
    const auto [x, y] = map_to_local(ev.position.x, ev.position.y);
    switch (ev.type)
    {
    case pointer_event_type::press:
        touched_ = ev.device == pointer_device_type::touch;
        press_selects_ = select_by_mouse && !touched_;
        if (!press_selects_)
        {
            return;
        }
        if (ev.button == mouse_button::right)
        {
            ev.accepted = true;
            open_context_menu(ev.position, false);
        }
        else if (ev.button == mouse_button::left)
        {
            ev.accepted = true;
            const auto self = item::tracking_from(this);
            if (active_focus_on_press)
            {
                force_active_focus(circle::focus_reason::mouse);
            }
            if (self)
            {
                begin_selection(ev, layout_->byte_at(x, y));
            }
        }
        break;
    case pointer_event_type::move:
        if (selecting_ &&
            (ev.buttons & mouse_buttons::left) != mouse_buttons::none)
        {
            ev.accepted = true;
            drag_selection(layout_->byte_at(x, y));
            return;
        }
        set_hovered_link(layout_->link_at(x, y));
        break;
    case pointer_event_type::release:
        if (ev.button == mouse_button::left)
        {
            selecting_ = false;
        }
        break;
    case pointer_event_type::cancel:
        selecting_ = false;
        break;
    }
}

void markdown_view::begin_selection(const pointer_event& ev, std::size_t byte)
{
    const auto& content = layout_->text();
    if (ev.click_count >= 3)
    {
        constexpr const char* separators = "\n\t";
        const auto before = byte == 0
                                ? std::string::npos
                                : content.find_last_of(separators, byte - 1);
        set_selection(
            before == std::string::npos ? 0 : before + 1,
            std::min(content.find_first_of(separators, byte), content.size()));
        return;
    }
    const bool extend =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    selecting_ = true;
    selecting_words_ = ev.click_count == 2;
    drag_start_ = drag_end_ = extend ? anchor_ : byte;
    if (selecting_words_ && !extend)
    {
        drag_start_ = word_start(content, byte);
        drag_end_ = word_end(content, byte);
        if (drag_start_ == drag_end_ && byte < content.size() &&
            content[byte] != '\n')
        {
            drag_end_ = utf8::next_codepoint(content, byte);
        }
    }
    drag_selection(byte);
}

void markdown_view::drag_selection(std::size_t byte)
{
    if (!selecting_words_)
    {
        set_selection(drag_start_, byte);
    }
    else if (byte >= drag_start_)
    {
        set_selection(drag_start_,
                      std::max(word_end(layout_->text(), byte), drag_end_));
    }
    else
    {
        set_selection(drag_end_, word_start(layout_->text(), byte));
    }
}

void markdown_view::set_selection(std::size_t anchor, std::size_t cursor)
{
    anchor_ = anchor;
    cursor_ = cursor;
    redraw();
    const auto [low, high] = std::minmax(anchor, cursor);
    const auto& content = layout_->text();
    const int start = utf8::utf16_length(content, low);
    const int end = utf8::utf16_length(content, high);
    auto selected = content.substr(low, high - low);
    const auto self = item::tracking_from(this);
    selection_start.set(start);
    if (self)
    {
        selection_end.set(end);
    }
    if (self)
    {
        selected_text.set(std::move(selected));
    }
}

void markdown_view::select(int start, int end)
{
    if (start < 0 || end < 0 || start > *length || end > *length)
    {
        return;
    }
    set_selection(utf8::byte_offset_for_utf16(layout_->text(), start),
                  utf8::byte_offset_for_utf16(layout_->text(), end));
}

void markdown_view::select_all()
{
    set_selection(0, layout_->text().size());
}

void markdown_view::select_word()
{
    set_selection(word_start(layout_->text(), cursor_),
                  word_end(layout_->text(), cursor_));
}

void markdown_view::deselect()
{
    set_selection(cursor_, cursor_);
}

void markdown_view::copy()
{
    if (auto* owner = scene(); owner && has_selection())
    {
        owner->set_clipboard_text(*selected_text);
    }
}

std::string markdown_view::get_text(int start, int end) const
{
    const auto byte = [&](int position) {
        return utf8::byte_offset_for_utf16(layout_->text(),
                                           std::clamp(position, 0, *length));
    };
    const auto first = byte(std::min(start, end));
    return layout_->text().substr(first, byte(std::max(start, end)) - first);
}

int markdown_view::position_at(unit x, unit y) const
{
    return utf8::utf16_length(layout_->text(), layout_->byte_at(x, y));
}

void markdown_view::handle_key(key_event& ev)
{
    constexpr auto modifiers = key_modifiers::control | key_modifiers::shift |
                               key_modifiers::alt | key_modifiers::meta;
    if (!active_focus || (ev.modifiers & modifiers) != key_modifiers::control)
    {
        return;
    }
    if (ev.key == key_code::c)
    {
        ev.accepted = true;
        copy();
    }
    else if (ev.key == key_code::a)
    {
        ev.accepted = true;
        select_all();
    }
}

void markdown_view::open_context_menu(point scene_position, bool selects_word)
{
    const auto self = item::tracking_from(this);
    if (active_focus_on_press)
    {
        force_active_focus(circle::focus_reason::mouse);
    }
    if (!self)
    {
        return;
    }
    const auto [x, y] = map_to_local(scene_position.x, scene_position.y);
    const auto byte = layout_->byte_at(x, y);
    const auto [low, high] = std::minmax(anchor_, cursor_);
    if (!has_selection() || byte < low || byte > high)
    {
        set_selection(byte, byte);
        if (self && selects_word)
        {
            select_word();
        }
    }
    if (!self)
    {
        return;
    }
    if (!context_menu_)
    {
        create_context_menu();
    }
    copy_item_->enabled = has_selection();
    select_all_item_->enabled = !layout_->text().empty();
    selection_held_by_menu_ = true;
    context_menu_->open_at(scene_position.x, scene_position.y);
}

void markdown_view::create_context_menu()
{
    context_menu_ = make_ptr<menu>();
    context_menu_->set_parent(item::tracking_from(this));
    context_menu_->closed += [this] { selection_held_by_menu_ = false; };
    copy_item_ = context_menu_->add_item("Copy");
    copy_item_->shortcut = "Ctrl+C";
    copy_item_->triggered += [this] { copy(); };
    select_all_item_ = context_menu_->add_item("Select All");
    select_all_item_->shortcut = "Ctrl+A";
    select_all_item_->triggered += [this] { select_all(); };
}

void markdown_view::update_cursor_shape()
{
    cursor_shape = hovered_index_ >= 0
                       ? circle::cursor_shape::pointing_hand_cursor
                   : select_by_mouse ? circle::cursor_shape::i_beam_cursor
                                     : circle::cursor_shape::arrow_cursor;
}

void markdown_view::set_hovered_link(int link)
{
    if (link == hovered_index_)
    {
        return;
    }
    hovered_index_ = link;
    update_cursor_shape();
    redraw();
    const std::string target =
        link >= 0 ? layout_->links()[static_cast<std::size_t>(link)]
                  : std::string{};
    const auto self = item::tracking_from(this);
    hovered_link.set(target);
    if (self)
    {
        link_hovered(target);
    }
}

std::string markdown_view::link_at(unit x, unit y) const
{
    const int link = layout_->link_at(x, y);
    return link >= 0 ? layout_->links()[static_cast<std::size_t>(link)]
                     : std::string{};
}

std::vector<markdown_view::heading> markdown_view::headings() const
{
    std::vector<heading> result;
    for (const auto& value : layout_->headings())
    {
        result.push_back({value.text, value.anchor, value.level, value.y});
    }
    return result;
}

std::optional<unit>
    markdown_view::anchor_position(std::string_view anchor) const
{
    const auto& headings = layout_->headings();
    const auto found =
        std::find_if(headings.begin(), headings.end(),
                     [&](const auto& value) { return value.anchor == anchor; });
    return found == headings.end() ? std::nullopt : std::optional{found->y};
}

void markdown_view::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::grouping;
}

void markdown_view::collect_accessible_children(
    std::vector<accessible_node>& nodes) const
{
    int part = 0;
    for (const auto& section : layout_->sections())
    {
        const int index = part++;
        if (section.begin == section.end)
        {
            continue;
        }
        accessible_node node;
        node.role = accessible_role::static_text;
        node.name =
            layout_->text().substr(section.begin, section.end - section.begin);
        node.source = item::tracking_from(const_cast<markdown_view*>(this));
        node.part = index;
        const auto [x, y] = map_to_scene(0, section.top);
        const auto [right, bottom] = map_to_scene(*width, section.bottom);
        node.bounds = {x, y, right - x, bottom - y};
        nodes.push_back(std::move(node));
    }
    item::collect_accessible_children(nodes);
}

} // namespace circle::experimental
