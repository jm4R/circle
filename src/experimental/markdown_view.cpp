#include <circle/experimental/markdown_view.hpp>

#include <circle/accessibility.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/theme.hpp>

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
    themed_pixel_size_.apply(palette.control_font_size);

    const auto update = [this] { update_document(); };
    text.value_changed() += update;
    font.value_changed += update;
    code_font_family.value_changed() += update;
    width.value_changed() += [this] { update_width(); };
    enabled.value_changed() += [this] { set_hovered_link(-1); };
    redraw_on(color, link_color);
    taps_->tapped += [this](const handler_point& point, mouse_button) {
        const auto link = link_at(point.position.x, point.position.y);
        if (!link.empty())
        {
            link_activated(link);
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
    layout_->set_document(detail::parse_markdown(*text), fonts);
    arranged_width_ = -1;
    implicit_width = std::ceil(layout_->natural_width());
    update_width();
    set_hovered_link(-1);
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
    set_hovered_link(-1);
}

void markdown_view::on_event(event& ev)
{
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::move && enabled)
    {
        const auto [x, y] =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y);
        set_hovered_link(layout_->link_at(x, y));
    }
}

void markdown_view::set_hovered_link(int link)
{
    if (link == hovered_index_)
    {
        return;
    }
    hovered_index_ = link;
    cursor_shape = link >= 0 ? circle::cursor_shape::pointing_hand_cursor
                             : circle::cursor_shape::arrow_cursor;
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
        if (section.text.empty())
        {
            continue;
        }
        accessible_node node;
        node.role = accessible_role::static_text;
        node.name = section.text;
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
