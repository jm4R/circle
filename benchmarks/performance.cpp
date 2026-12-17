#include "private/text_layout.hpp"

#include <circle/layout.hpp>
#include <circle/multi_effect.hpp>
#include <circle/rectangle.hpp>
#include <circle/render_target.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text_edit.hpp>

#include <include/codec/SkCodec.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>
#include <include/encode/SkPngEncoder.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace circle;

namespace {
volatile std::size_t observed = 0;

void require(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

template <typename Operation>
void measure(const char* name, int batch, Operation operation)
{
    for (int warmup = 0; warmup < 2; ++warmup)
    {
        operation();
    }
    std::vector<double> samples;
    for (int sample = 0; sample < 21; ++sample)
    {
        const auto start = std::chrono::steady_clock::now();
        for (int iteration = 0; iteration < batch; ++iteration)
        {
            operation();
        }
        const auto elapsed = std::chrono::steady_clock::now() - start;
        samples.push_back(
            std::chrono::duration<double, std::milli>(elapsed).count() / batch);
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "{\"name\":\"" << name << "\",\"median_ms\":" << samples[10]
              << ",\"p95_ms\":" << samples[19]
              << ",\"samples\":21,\"batch\":" << batch << ",\"compiler\":\""
              << CIRCLE_BENCHMARK_COMPILER << "\",\"configuration\":\""
              << CIRCLE_BENCHMARK_CONFIGURATION << "\"}\n";
}

std::string document(std::size_t bytes)
{
    std::string result;
    const std::string paragraph = "Circle text layout and editing baseline.\n";
    while (result.size() < bytes)
    {
        result += paragraph;
    }
    result.resize(bytes);
    return result;
}

void traversal()
{
    auto root = make_ptr<item>();
    for (int branch = 0; branch < 32; ++branch)
    {
        auto parent = root->add<item>();
        for (int index = 0; index < 32; ++index)
        {
            auto child = parent->add<item>();
            child->width = 16;
            child->height = 16;
        }
    }
    root->polish_tree();
    measure("hit_test_1024_leaves", 32, [&] {
        require(root->find_mouse_target(8, 8) == nullptr,
                "plain items unexpectedly consume input");
        observed = root->children().size();
    });
}

void layout_baseline()
{
    auto row = make_ptr<row_layout>();
    row->width = 4096;
    row->height = 32;
    for (int index = 0; index < 256; ++index)
    {
        auto child = row->add<item>();
        child->implicit_width = 8;
        child->implicit_height = 16;
        child->layout().fill_width = true;
    }
    row->polish_tree();
    bool alternate = false;
    measure("row_layout_256", 8, [&] {
        alternate = !alternate;
        row->width = alternate ? 4097 : 4096;
        row->polish_tree();
        observed = static_cast<std::size_t>(*row->children().back()->x);
    });
}

void text_layout()
{
    circle::font descriptor;
    descriptor.pixel_size = 16;
    const auto font = detail::make_sk_font(descriptor);
    require(font.has_value(), "no benchmark typeface");
    const auto content = document(64 * 1024);
    detail::text_layout text;
    measure("text_layout_64k", 2, [&] {
        text.layout(content, *font, detail::text_wrap::word, 480, 80);
        observed = text.line_count();
    });

    // Distinct paragraphs outnumber the shaping cache, so every layout
    // shapes every paragraph again.
    std::string unique_content;
    for (int paragraph = 0; unique_content.size() < 64 * 1024; ++paragraph)
    {
        unique_content += "Circle text layout and editing baseline " +
                          std::to_string(paragraph) + ".\n";
    }
    unique_content.resize(64 * 1024);
    measure("text_layout_64k_unique", 2, [&] {
        text.layout(unique_content, *font, detail::text_wrap::word, 480, 80);
        observed = text.line_count();
    });
}

void editing()
{
    text_edit editor;
    editor.text = document(1024 * 1024);
    const int position = static_cast<int>(editor.text->size() - 8);
    const auto original_size = editor.text->size();
    measure("text_edit_1m_insert_undo", 8, [&] {
        editor.insert(position, "x");
        editor.undo();
        require(editor.text->size() == original_size,
                "edit/undo changed benchmark document size");
        observed = editor.text->size();
    });
}

void image_decode()
{
    const auto surface =
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(256, 256));
    require(static_cast<bool>(surface),
            "PNG fixture surface allocation failed");
    surface->getCanvas()->clear(SK_ColorBLUE);
    const auto encoded =
        SkPngEncoder::Encode(nullptr, surface->makeImageSnapshot().get(), {});
    require(static_cast<bool>(encoded), "PNG fixture encoding failed");
    const auto info = SkImageInfo::MakeN32Premul(256, 256);
    std::vector<std::byte> pixels(info.computeMinByteSize());
    measure("png_decode_256", 8, [&] {
        const auto codec = SkCodec::MakeFromData(encoded);
        require(static_cast<bool>(codec), "PNG codec creation failed");
        require(codec->getPixels(info, pixels.data(), info.minRowBytes()) ==
                    SkCodec::kSuccess,
                "PNG decode failed");
        observed = std::to_integer<unsigned>(pixels.front());
    });
}

void effects(runtime& host)
{
    scene view{host, 256, 256};
    raster_target target{256, 256};
    auto source = view.content_item()->add<rectangle>();
    source->x = 64;
    source->y = 64;
    source->width = 128;
    source->height = 128;
    source->layer.enabled = true;
    auto effect = view.content_item()->add<multi_effect>();
    effect->source = source;
    effect->x = 64;
    effect->y = 64;
    effect->width = 128;
    effect->height = 128;
    effect->blur_enabled = true;
    effect->blur = 0.5f;
    effect->shadow_enabled = true;
    require(view.render(target, {render_background::transparent}) ==
                render_result::rendered,
            "effect fixture failed to render");
    const auto pixels = target.read_pixels();
    const auto outside_alpha = 128 * pixels.row_bytes + 56 * 4 + 3;
    require(std::to_integer<unsigned>(pixels.data.at(outside_alpha)) > 0,
            "effect fixture has no blur/shadow outside its source");
    bool alternate = false;
    measure("raster_layer_effect_256", 2, [&] {
        alternate = !alternate;
        source->color = alternate ? red : blue;
        require(view.render(target, {render_background::transparent}) ==
                    render_result::rendered,
                "effect benchmark failed to render");
        observed = target.row_bytes();
    });
}
} // namespace

int main()
{
    try
    {
        std::cout << std::setprecision(9);
        runtime host;
        traversal();
        layout_baseline();
        text_layout();
        editing();
        image_decode();
        effects(host);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
