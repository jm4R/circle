#include "private/text_shaping.hpp"

#include "private/display_text.hpp"
#include "private/font_fallback.hpp"

#include <circle/utils/utf8.hpp>

#include <include/core/SkFontMgr.h>
#include <include/core/SkTypeface.h>

#ifdef CIRCLE_TEXT_SHAPING
#    include <include/private/SkTArray.h>
#    include <modules/skshaper/include/SkShaper.h>
#    include <modules/skshaper/include/SkShaper_harfbuzz.h>
#    include <modules/skshaper/include/SkShaper_skunicode.h>
#    include <modules/skunicode/include/SkUnicode.h>
#    include <modules/skunicode/include/SkUnicode_icu.h>

// From the ICU library built into Skia's skunicode.
extern "C" std::int32_t u_toupper(std::int32_t code_point);
extern "C" std::int32_t u_getIntPropertyValue(std::int32_t code_point,
                                              std::int32_t property);
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace circle::detail {

namespace {

struct code_points
{
    std::vector<std::size_t> offsets; // starts, followed by the text size
    std::vector<SkUnichar> values;
};

// Decodes well-formed UTF-8 (editor text is sanitized); a malformed byte
// becomes U+FFFD and advances one byte.
code_points decode(std::string_view text)
{
    code_points result;
    result.offsets.reserve(text.size() + 1);
    result.values.reserve(text.size());
    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    const auto size = text.size();
    std::size_t offset = 0;
    while (offset < size)
    {
        const unsigned lead = bytes[offset];
        std::size_t length = 1;
        SkUnichar value = static_cast<SkUnichar>(lead);
        if (lead >= 0xf0 && offset + 3 < size)
        {
            length = 4;
            value = static_cast<SkUnichar>(((lead & 0x07u) << 18) |
                                           ((bytes[offset + 1] & 0x3fu) << 12) |
                                           ((bytes[offset + 2] & 0x3fu) << 6) |
                                           (bytes[offset + 3] & 0x3fu));
        }
        else if (lead >= 0xe0 && lead < 0xf0 && offset + 2 < size)
        {
            length = 3;
            value = static_cast<SkUnichar>(((lead & 0x0fu) << 12) |
                                           ((bytes[offset + 1] & 0x3fu) << 6) |
                                           (bytes[offset + 2] & 0x3fu));
        }
        else if (lead >= 0xc0 && lead < 0xe0 && offset + 1 < size)
        {
            length = 2;
            value = static_cast<SkUnichar>(((lead & 0x1fu) << 6) |
                                           (bytes[offset + 1] & 0x3fu));
        }
        else if (lead >= 0x80)
        {
            value = 0xfffd;
        }
        result.offsets.push_back(offset);
        result.values.push_back(value);
        offset += length;
    }
    result.offsets.push_back(size);
    return result;
}

constexpr SkUnichar left_to_right_mark = 0x200e;
constexpr SkUnichar right_to_left_mark = 0x200f;
constexpr SkUnichar byte_order_mark = 0xfeff;

// Neutral characters inside the right-to-left blocks: the ornate parentheses
// and the zero width no-break space (byte order mark).
bool is_neutral_in_right_to_left_block(SkUnichar value)
{
    return value == 0xfd3e || value == 0xfd3f || value == byte_order_mark;
}

bool in_right_to_left_block(SkUnichar value)
{
    const bool block = (value >= 0x0590 && value <= 0x08ff) ||
                       (value >= 0xfb1d && value <= 0xfdff) ||
                       (value >= 0xfe70 && value <= 0xfeff) ||
                       (value >= 0x10800 && value <= 0x10fff) ||
                       (value >= 0x1e800 && value <= 0x1efff);
    return (block && !is_neutral_in_right_to_left_block(value)) ||
           value == right_to_left_mark;
}

bool is_strong_left_to_right(SkUnichar value)
{
    if ((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
        value == left_to_right_mark)
    {
        return true;
    }
    if (value < 0xc0 || value == 0xd7 || value == 0xf7 ||
        is_neutral_in_right_to_left_block(value))
    {
        return false;
    }
    const bool symbols = (value >= 0x2000 && value <= 0x2bff) ||
                         (value >= 0x3000 && value <= 0x303f) ||
                         (value >= 0xfe00 && value <= 0xfe0f) ||
                         (value >= 0x1f000 && value <= 0x1faff);
    const bool combining = (value >= 0x0300 && value <= 0x036f);
    return !symbols && !combining && !in_right_to_left_block(value);
}

bool is_combining(SkUnichar value)
{
    return (value >= 0x0300 && value <= 0x036f) ||
           (value >= 0x1ab0 && value <= 0x1aff) ||
           (value >= 0x1dc0 && value <= 0x1dff) ||
           (value >= 0x20d0 && value <= 0x20ff) ||
           (value >= 0xfe20 && value <= 0xfe2f) ||
           (value >= 0xfe00 && value <= 0xfe0f) ||
           (value >= 0x1f3fb && value <= 0x1f3ff) ||
           (value >= 0xe0100 && value <= 0xe01ef) || value == 0x200d;
}

bool is_ideographic(SkUnichar value)
{
    return (value >= 0x3040 && value <= 0x9fff) ||
           (value >= 0xac00 && value <= 0xd7af) ||
           (value >= 0xf900 && value <= 0xfaff) ||
           (value >= 0x20000 && value <= 0x3ffff);
}

bool is_space(SkUnichar value)
{
    return value == ' ' || value == '\t' || value == 0x3000 || value == 0x00a0;
}

std::vector<std::uint8_t> segment_simply(std::string_view text)
{
    std::vector<std::uint8_t> flags(text.size() + 1, 0);
    const auto points = decode(text);
    for (std::size_t i = 0; i < points.values.size(); ++i)
    {
        const auto value = points.values[i];
        const auto offset = points.offsets[i];
        const bool joined = i > 0 && points.values[i - 1] == 0x200d;
        const bool second_flag =
            value >= 0x1f1e6 && value <= 0x1f1ff && i > 0 &&
            points.values[i - 1] >= 0x1f1e6 &&
            points.values[i - 1] <= 0x1f1ff &&
            (flags[points.offsets[i - 1]] & grapheme_start);
        if (!is_combining(value) && !joined && !second_flag)
        {
            flags[offset] |= grapheme_start;
        }
        if (is_space(value))
        {
            flags[offset] |= whitespace;
        }
        if (i > 0 && (flags[offset] & grapheme_start) &&
            (is_space(points.values[i - 1]) ||
             is_ideographic(points.values[i - 1]) || is_ideographic(value)) &&
            !is_space(value))
        {
            flags[offset] |= break_opportunity;
        }
    }
    flags[text.size()] |= grapheme_start | break_opportunity;
    return flags;
}

// Caret positions from per-glyph clusters, extents and directions.
struct glyph_info
{
    std::size_t cluster;
    float left;
    float right;
    bool right_to_left;
};

std::vector<float> carets_from_glyphs(const code_points& points,
                                      std::vector<glyph_info> glyphs,
                                      bool base_right_to_left, float width)
{
    const auto count = points.values.size();
    std::vector<float> carets(count + 1, base_right_to_left ? width : 0.0f);
    if (glyphs.empty())
    {
        return carets;
    }
    const auto by_cluster = [](const glyph_info& a, const glyph_info& b) {
        return a.cluster < b.cluster;
    };
    if (!std::is_sorted(glyphs.begin(), glyphs.end(), by_cluster))
    {
        std::stable_sort(glyphs.begin(), glyphs.end(), by_cluster);
    }
    // Merge glyphs of one cluster.
    std::vector<glyph_info> clusters;
    for (const auto& glyph : glyphs)
    {
        if (!clusters.empty() && clusters.back().cluster == glyph.cluster)
        {
            clusters.back().left = std::min(clusters.back().left, glyph.left);
            clusters.back().right =
                std::max(clusters.back().right, glyph.right);
        }
        else
        {
            clusters.push_back(glyph);
        }
    }
    std::size_t current = 0;
    for (std::size_t index = 0; index <= count; ++index)
    {
        const auto offset = points.offsets[index];
        while (current + 1 < clusters.size() &&
               clusters[current + 1].cluster <= offset)
        {
            ++current;
        }
        const auto& owner = clusters[current];
        if (index == count)
        {
            carets[index] = owner.right_to_left ? owner.left : owner.right;
            continue;
        }
        if (offset < owner.cluster)
        {
            carets[index] = owner.right_to_left ? owner.right : owner.left;
            continue;
        }
        const auto cluster_end = current + 1 < clusters.size()
                                     ? clusters[current + 1].cluster
                                     : points.offsets.back();
        const auto first = static_cast<std::size_t>(
            std::lower_bound(points.offsets.begin(), points.offsets.end(),
                             owner.cluster) -
            points.offsets.begin());
        const auto last = static_cast<std::size_t>(
            std::lower_bound(points.offsets.begin(), points.offsets.end(),
                             cluster_end) -
            points.offsets.begin());
        const float span = owner.right - owner.left;
        const float fraction = last > first
                                   ? static_cast<float>(index - first) /
                                         static_cast<float>(last - first)
                                   : 0.0f;
        carets[index] = owner.right_to_left ? owner.right - span * fraction
                                            : owner.left + span * fraction;
    }
    return carets;
}

shaped_line shape_simply(std::string_view text, const SkFont& font)
{
    shaped_line result;
    const auto points = decode(text);
    const auto count = points.values.size();
    std::vector<SkGlyphID> glyphs(count);
    font.unicharsToGlyphs(points.values, glyphs);
    std::vector<float> widths(count);
    font.getWidths(glyphs, widths);
    result.carets.assign(count + 1, 0.0f);
    for (std::size_t i = 0; i < count; ++i)
    {
        result.carets[i + 1] = result.carets[i] + widths[i];
    }
    result.width = result.carets[count];
    if (!text.empty())
    {
        result.blob = SkTextBlob::MakeFromText(text.data(), text.size(), font,
                                               SkTextEncoding::kUTF8);
    }
    return result;
}

#ifdef CIRCLE_TEXT_SHAPING

class glyph_collector final : public SkShaper::RunHandler
{
public:
    explicit glyph_collector(shaped_paragraph* paragraph = nullptr)
        : paragraph_{paragraph}
    {
    }

    void beginLine() override {}
    void runInfo(const RunInfo&) override {}
    void commitRunInfo() override {}

    Buffer runBuffer(const RunInfo& info) override
    {
        if (paragraph_)
        {
            auto& run = paragraph_->runs.emplace_back();
            run.font = info.fFont;
            run.glyphs.resize(info.glyphCount);
            run.positions.resize(info.glyphCount);
            run.clusters.resize(info.glyphCount);
            glyphs_buffer_ = run.glyphs.data();
            positions_ = run.positions.data();
            return {glyphs_buffer_,
                    positions_,
                    nullptr,
                    run.clusters.data(),
                    {x_, 0}};
        }
        const auto count = static_cast<int>(info.glyphCount);
        const auto& run = builder_.allocRunPos(info.fFont, count);
        positions_ = run.points();
        glyphs_buffer_ = run.glyphs;
        clusters_.assign(info.glyphCount, 0);
        return {run.glyphs, positions_, nullptr, clusters_.data(), {x_, 0}};
    }

    void commitRunBuffer(const RunInfo& info) override
    {
        const float run_end = x_ + info.fAdvance.fX;
        if (paragraph_)
        {
            paragraph_->runs.back().end = run_end;
            x_ = run_end;
            return;
        }
        const bool right_to_left = (info.fBidiLevel & 1) != 0;
        // Glyph extents follow visual order; the next glyph or the run end
        // bounds each glyph.
        for (std::size_t i = 0; i < info.glyphCount; ++i)
        {
            const float left = positions_[i].fX;
            const float right =
                i + 1 < info.glyphCount ? positions_[i + 1].fX : run_end;
            glyphs_.push_back({clusters_[i], std::min(left, right),
                               std::max(left, right), right_to_left});
        }
        x_ = run_end;
    }

    void commitLine() override {}

    sk_sp<SkTextBlob> blob() { return builder_.make(); }
    float width() const { return x_; }
    std::vector<glyph_info>& glyphs() { return glyphs_; }

private:
    SkTextBlobBuilder builder_;
    shaped_paragraph* paragraph_{};
    SkGlyphID* glyphs_buffer_{};
    SkPoint* positions_{};
    std::vector<std::uint32_t> clusters_;
    std::vector<glyph_info> glyphs_;
    float x_{};
};

struct shaping_engine
{
    shaping_engine()
        : unicode{SkUnicodes::ICU::Make()}, fallback{fallback_font_manager()}
    {
        if (unicode)
        {
            reordering = SkShapers::HB::ShaperDrivenWrapper(unicode, fallback);
            logical = SkShapers::HB::ShapeDontWrapOrReorder(unicode, fallback);
        }
    }

    bool ready() const { return unicode && reordering && logical; }

    // The process locale's language, looked up once: a std::locale per
    // shaping call costs more than shaping a short paragraph.
    std::string language = [] {
        auto language_iterator = SkShaper::MakeStdLanguageRunIterator("", 0);
        return std::string{
            language_iterator ? language_iterator->currentLanguage() : ""};
    }();
    sk_sp<SkUnicode> unicode;
    sk_sp<SkFontMgr> fallback;
    std::unique_ptr<SkShaper> reordering;
    std::unique_ptr<SkShaper> logical;
};

shaping_engine& engine()
{
    thread_local shaping_engine value;
    return value;
}

bool shape(const SkShaper& shaper, std::string_view text, const SkFont& font,
           bool right_to_left, glyph_collector& collector)
{
    auto& state = engine();
    const auto* data = text.data();
    const auto size = text.size();
    const auto points = decode(text);
    std::vector<SkGlyphID> primary(points.values.size());
    font.unicharsToGlyphs(points.values, primary);
    const bool covered = std::find(primary.begin(), primary.end(),
                                   SkGlyphID{0}) == primary.end();
    std::unique_ptr<SkShaper::FontRunIterator> fonts =
        state.fallback && !covered
            ? SkShaper::MakeFontMgrRunIterator(data, size, font, state.fallback)
            : std::make_unique<SkShaper::TrivialFontRunIterator>(font, size);
    std::unique_ptr<SkShaper::BiDiRunIterator> bidi;
    if (right_to_left || contains_right_to_left(text))
    {
        bidi = SkShapers::unicode::BidiRunIterator(state.unicode, data, size,
                                                   right_to_left ? 1 : 0);
    }
    else
    {
        bidi = std::make_unique<SkShaper::TrivialBiDiRunIterator>(0, size);
    }
    const bool ascii = std::all_of(text.begin(), text.end(), [](char value) {
        return static_cast<unsigned char>(value) < 0x80;
    });
    std::unique_ptr<SkShaper::ScriptRunIterator> script;
    if (ascii)
    {
        script = std::make_unique<SkShaper::TrivialScriptRunIterator>(
            SkSetFourByteTag('L', 'a', 't', 'n'), size);
    }
    else
    {
        script = SkShapers::HB::ScriptRunIterator(data, size);
    }
    auto language = std::make_unique<SkShaper::TrivialLanguageRunIterator>(
        state.language.c_str(), size);
    if (!fonts || !bidi || !script || !language)
    {
        return false;
    }
    shaper.shape(data, size, *fonts, *bidi, *script, *language, nullptr, 0,
                 std::numeric_limits<float>::max(), &collector);
    return true;
}

#endif

} // namespace

bool text_shaping_available()
{
#ifdef CIRCLE_TEXT_SHAPING
    return engine().ready();
#else
    return false;
#endif
}

bool is_right_to_left(std::string_view text)
{
    const auto points = decode(text);
    for (const auto value : points.values)
    {
        if (in_right_to_left_block(value))
        {
            return true;
        }
        if (is_strong_left_to_right(value))
        {
            return false;
        }
    }
    return false;
}

shaped_line shape_line(std::string_view text, const SkFont& font,
                       bool right_to_left)
{
#ifdef CIRCLE_TEXT_SHAPING
    if (!text.empty() && text_shaping_available())
    {
        glyph_collector collector;
        if (shape(*engine().reordering, text, font, right_to_left, collector))
        {
            shaped_line result;
            result.width = collector.width();
            result.carets =
                carets_from_glyphs(decode(text), std::move(collector.glyphs()),
                                   right_to_left, result.width);
            result.blob = collector.blob();
            return result;
        }
    }
#endif
    static_cast<void>(right_to_left);
    return shape_simply(text, font);
}

std::vector<float> code_point_advances(std::string_view text,
                                       const SkFont& font)
{
    const auto points = decode(text);
    const auto count = points.values.size();
#ifdef CIRCLE_TEXT_SHAPING
    if (count > 0 && text_shaping_available())
    {
        glyph_collector collector;
        if (shape(*engine().logical, text, font, is_right_to_left(text),
                  collector))
        {
            std::vector<float> advances(count, 0.0f);
            for (const auto& glyph : collector.glyphs())
            {
                const auto index =
                    static_cast<std::size_t>(
                        std::upper_bound(points.offsets.begin(),
                                         points.offsets.end() - 1,
                                         glyph.cluster) -
                        points.offsets.begin()) -
                    1;
                advances[std::min(index, count - 1)] +=
                    glyph.right - glyph.left;
            }
            return advances;
        }
    }
#endif
    std::vector<SkGlyphID> glyphs(count);
    font.unicharsToGlyphs(points.values, glyphs);
    std::vector<float> advances(count);
    font.getWidths(glyphs, advances);
    return advances;
}

bool contains_right_to_left(std::string_view text)
{
    for (const auto value : decode(text).values)
    {
        if (in_right_to_left_block(value))
        {
            return true;
        }
    }
    return false;
}

namespace {

struct shaping_key
{
    SkTypefaceID typeface{};
    float size{};
    float scale_x{};
    float skew_x{};
    std::uint32_t flags{};
    std::string text;

    bool operator==(const shaping_key& other) const
    {
        return typeface == other.typeface && size == other.size &&
               scale_x == other.scale_x && skew_x == other.skew_x &&
               flags == other.flags && text == other.text;
    }
};

struct shaping_key_hash
{
    std::size_t operator()(const shaping_key& key) const
    {
        auto value = std::hash<std::string>{}(key.text);
        const auto mix = [&value](std::size_t part) {
            value ^= part + 0x9e3779b97f4a7c15ull + (value << 6) + (value >> 2);
        };
        mix(key.typeface);
        mix(std::hash<float>{}(key.size));
        mix(std::hash<float>{}(key.scale_x));
        mix(std::hash<float>{}(key.skew_x));
        mix(key.flags);
        return value;
    }
};

shaping_key make_key(std::string_view text, const SkFont& font)
{
    shaping_key key;
    key.typeface = font.getTypeface() ? font.getTypeface()->uniqueID() : 0;
    key.size = font.getSize();
    key.scale_x = font.getScaleX();
    key.skew_x = font.getSkewX();
    key.flags = static_cast<std::uint32_t>(font.getEdging()) |
                static_cast<std::uint32_t>(font.getHinting()) << 4 |
                (font.isEmbolden() ? 1u << 8 : 0u) |
                (font.isSubpixel() ? 1u << 9 : 0u) |
                (font.isLinearMetrics() ? 1u << 10 : 0u) |
                (font.isBaselineSnap() ? 1u << 11 : 0u) |
                (font.isForceAutoHinting() ? 1u << 12 : 0u) |
                (font.isEmbeddedBitmaps() ? 1u << 13 : 0u);
    key.text.assign(text);
    return key;
}

// Keeps the most recently used results of shaping a text with a font.
template <typename Value>
class shaping_cache
{
public:
    static constexpr std::size_t capacity = 1024;
    static constexpr std::size_t longest_text = 4096;

    std::shared_ptr<const Value> find(const shaping_key& key)
    {
        const auto found = entries_.find(key);
        if (found == entries_.end())
        {
            return {};
        }
        order_.splice(order_.begin(), order_, found->second.position);
        return found->second.value;
    }

    void insert(shaping_key key, std::shared_ptr<const Value> value)
    {
        if (key.text.size() > longest_text)
        {
            return;
        }
        if (entries_.size() >= capacity)
        {
            entries_.erase(*order_.back());
            order_.pop_back();
        }
        auto [position, inserted] =
            entries_.emplace(std::move(key), entry{std::move(value), {}});
        if (inserted)
        {
            order_.push_front(&position->first);
            position->second.position = order_.begin();
        }
    }

private:
    struct entry
    {
        std::shared_ptr<const Value> value;
        std::list<const shaping_key*>::iterator position;
    };

    std::unordered_map<shaping_key, entry, shaping_key_hash> entries_;
    std::list<const shaping_key*> order_;
};

} // namespace

std::shared_ptr<const shaped_paragraph> shape_paragraph(std::string_view text,
                                                        const SkFont& font)
{
    auto result = std::make_shared<shaped_paragraph>();
#ifdef CIRCLE_TEXT_SHAPING
    if (!text.empty() && text_shaping_available())
    {
        thread_local shaping_cache<shaped_paragraph> cache;
        auto key = make_key(text, font);
        if (auto cached = cache.find(key))
        {
            return cached;
        }
        glyph_collector collector{result.get()};
        if (!shape(*engine().logical, text, font, false, collector))
        {
            result->runs.clear();
        }
        result->width = collector.width();
        cache.insert(std::move(key), result);
    }
#else
    static_cast<void>(text);
    static_cast<void>(font);
#endif
    return result;
}

std::shared_ptr<const shaped_line> shape_label(std::string_view text,
                                               const SkFont& font)
{
    thread_local shaping_cache<shaped_line> cache;
    auto key = make_key(text, font);
    if (auto cached = cache.find(key))
    {
        return cached;
    }
    const auto shown = display_text(std::string{text});
    auto result = std::make_shared<const shaped_line>(
        shape_line(shown, font, is_right_to_left(shown)));
    cache.insert(std::move(key), result);
    return result;
}

namespace {

// Whether a cursive letter here connects to its neighbours, so a cut next to
// it has to keep the connected shape.
bool joins([[maybe_unused]] SkUnichar value)
{
#ifdef CIRCLE_TEXT_SHAPING
    constexpr std::int32_t joining_type = 0x1007;
    constexpr std::int32_t non_joining = 0;
    constexpr std::int32_t transparent = 5;
    const auto type = u_getIntPropertyValue(value, joining_type);
    return type != non_joining && type != transparent;
#else
    return false;
#endif
}

} // namespace

std::string ellipsis_for(const SkFont& font)
{
    const bool available =
        text_shaping_available() ||
        (font.getTypeface() && font.getTypeface()->unicharToGlyph(0x2026) != 0);
    return available ? "\xe2\x80\xa6" : "...";
}

bool exceeds_width(float content, float width)
{
    return content > width + 1.0f / 64.0f;
}

elided_text elide_text(std::string_view text, const SkFont& font, float width,
                       text_elide mode, float tab_stop_distance)
{
    const auto points = decode(text);
    const auto count = points.values.size();
    const auto advances = code_point_advances(text, font);
    // Distance from the start to every code point boundary.
    std::vector<float> x(count + 1, 0.0f);
    for (std::size_t index = 0; index < count; ++index)
    {
        x[index + 1] = points.values[index] == '\t' && tab_stop_distance > 0
                           ? (std::floor(x[index] / tab_stop_distance) + 1) *
                                 tab_stop_distance
                           : x[index] + advances[index];
    }
    if (!exceeds_width(x[count], width))
    {
        return {std::string{text}, text.size()};
    }

    const std::string ellipsis = ellipsis_for(font);
    const float available = width - shape_label(ellipsis, font)->width;
    if (available < 0)
    {
        return {};
    }

    const auto segments = segment_text(text);
    const auto next_boundary = [&](std::size_t index) {
        do
        {
            ++index;
        } while (index < count &&
                 !(segments[points.offsets[index]] & grapheme_start));
        return index;
    };
    const auto previous_boundary = [&](std::size_t index) {
        do
        {
            --index;
        } while (index > 0 &&
                 !(segments[points.offsets[index]] & grapheme_start));
        return index;
    };

    // Code points [0, left) and [right, count) stay. In the middle mode both
    // sides grow together, one cluster each.
    std::size_t left = 0;
    std::size_t right = count;
    while (left < right)
    {
        const auto next_left =
            mode == text_elide::left ? left : next_boundary(left);
        const auto next_right =
            mode == text_elide::right ? right : previous_boundary(right);
        if (next_left > next_right ||
            x[next_left] + x[count] - x[next_right] >= available)
        {
            break;
        }
        left = next_left;
        right = next_right;
    }

    constexpr std::string_view zero_width_joiner = "\xe2\x80\x8d";
    elided_text result;
    result.prefix = points.offsets[left];
    result.text = text.substr(0, result.prefix);
    if (left > 0 && left < count && joins(points.values[left]))
    {
        result.text += zero_width_joiner;
    }
    result.text += ellipsis;
    if (right > 0 && right < count && joins(points.values[right - 1]))
    {
        result.text += zero_width_joiner;
    }
    result.text += text.substr(points.offsets[right]);
    return result;
}

std::vector<float> code_point_advances(const shaped_paragraph& paragraph,
                                       std::string_view text)
{
    const auto points = decode(text);
    const auto count = points.values.size();
    std::vector<float> advances(count, 0.0f);
    if (count == 0)
    {
        return advances;
    }
    for (const auto& run : paragraph.runs)
    {
        for (std::size_t i = 0; i < run.glyphs.size(); ++i)
        {
            const float right =
                i + 1 < run.glyphs.size() ? run.positions[i + 1].fX : run.end;
            const auto index = static_cast<std::size_t>(
                                   std::upper_bound(points.offsets.begin(),
                                                    points.offsets.end() - 1,
                                                    run.clusters[i]) -
                                   points.offsets.begin()) -
                               1;
            advances[std::min(index, count - 1)] += right - run.positions[i].fX;
        }
    }
    return advances;
}

shaped_line cut_line(const shaped_paragraph& paragraph, std::string_view text,
                     std::size_t begin, std::size_t end)
{
    const auto line_text = text.substr(begin, end - begin);
    const auto points = decode(line_text);
    shaped_line result;
    SkTextBlobBuilder builder;
    std::vector<glyph_info> glyphs;
    std::optional<float> origin;
    float right_edge = 0;
    for (const auto& run : paragraph.runs)
    {
        // Left-to-right clusters never decrease within a run.
        const auto first = static_cast<std::size_t>(
            std::lower_bound(run.clusters.begin(), run.clusters.end(), begin) -
            run.clusters.begin());
        const auto last = static_cast<std::size_t>(
            std::lower_bound(run.clusters.begin(), run.clusters.end(), end) -
            run.clusters.begin());
        if (first >= last)
        {
            continue;
        }
        if (!origin)
        {
            origin = run.positions[first].fX;
        }
        const auto count = static_cast<int>(last - first);
        const auto& buffer = builder.allocRunPos(run.font, count);
        auto* positions = buffer.points();
        for (std::size_t i = first; i < last; ++i)
        {
            buffer.glyphs[i - first] = run.glyphs[i];
            positions[i - first] = {run.positions[i].fX - *origin,
                                    run.positions[i].fY};
            const float right =
                i + 1 < run.glyphs.size() ? run.positions[i + 1].fX : run.end;
            glyphs.push_back({run.clusters[i] - begin,
                              run.positions[i].fX - *origin, right - *origin,
                              false});
            right_edge = std::max(right_edge, right - *origin);
        }
    }
    result.width = right_edge;
    result.carets =
        carets_from_glyphs(points, std::move(glyphs), false, result.width);
    if (origin)
    {
        result.blob = builder.make();
    }
    return result;
}

namespace {

// UAX #14 line break classes of the ASCII subset segment_ascii() handles.
enum class ascii_break_class
{
    alphabetic,
    numeric,
    space,
    infix_separator,
    exclamation,
    quotation,
    unsupported
};

ascii_break_class classify_ascii(char value)
{
    if ((value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z'))
    {
        return ascii_break_class::alphabetic;
    }
    if (value >= '0' && value <= '9')
    {
        return ascii_break_class::numeric;
    }
    switch (value)
    {
    case ' ':
        return ascii_break_class::space;
    case '.':
    case ',':
    case ';':
    case ':':
        return ascii_break_class::infix_separator;
    case '!':
    case '?':
        return ascii_break_class::exclamation;
    case '\'':
    case '"':
        return ascii_break_class::quotation;
    default:
        return ascii_break_class::unsupported;
    }
}

// Exactly what ICU's default rules produce for text drawn only from these
// classes (verified against ICU by the test suite); nothing otherwise.
std::optional<std::vector<std::uint8_t>> segment_ascii(std::string_view text)
{
    std::vector<ascii_break_class> classes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        classes[i] = classify_ascii(text[i]);
        if (classes[i] == ascii_break_class::unsupported)
        {
            return std::nullopt;
        }
    }
    using kind = ascii_break_class;
    std::vector<std::uint8_t> flags(text.size() + 1, grapheme_start);
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (classes[i] == kind::space)
        {
            flags[i] |= whitespace;
        }
        if (i == 0)
        {
            continue;
        }
        const auto previous = classes[i - 1];
        const auto current = classes[i];
        const bool next_numeric =
            i + 1 < text.size() && classes[i + 1] == kind::numeric;
        const bool after_space =
            previous == kind::space && current != kind::space &&
            current != kind::exclamation &&
            (current != kind::infix_separator || next_numeric);
        const bool after_exclamation =
            previous == kind::exclamation &&
            (current == kind::alphabetic || current == kind::numeric);
        if (after_space || after_exclamation)
        {
            flags[i] |= break_opportunity;
        }
    }
    flags[text.size()] |= break_opportunity;
    return flags;
}

} // namespace

std::vector<std::uint8_t> segment_text_with_unicode(std::string_view text)
{
#ifdef CIRCLE_TEXT_SHAPING
    if (!text.empty() && text_shaping_available())
    {
        std::string copy{text};
        skia_private::TArray<SkUnicode::CodeUnitFlags, true> computed;
        if (engine().unicode->computeCodeUnitFlags(
                copy.data(), static_cast<int>(copy.size()), false, &computed))
        {
            std::vector<std::uint8_t> flags(text.size() + 1, 0);
            for (int i = 0; i < computed.size() &&
                            static_cast<std::size_t>(i) <= text.size();
                 ++i)
            {
                const auto value = computed[i];
                if (SkUnicode::hasGraphemeStartFlag(value))
                {
                    flags[static_cast<std::size_t>(i)] |= grapheme_start;
                }
                if (SkUnicode::hasSoftLineBreakFlag(value) ||
                    SkUnicode::hasHardLineBreakFlag(value))
                {
                    flags[static_cast<std::size_t>(i)] |= break_opportunity;
                }
                if (SkUnicode::hasPartOfWhiteSpaceBreakFlag(value))
                {
                    flags[static_cast<std::size_t>(i)] |= whitespace;
                }
            }
            flags[text.size()] |= grapheme_start | break_opportunity;
            flags[0] &= static_cast<std::uint8_t>(~break_opportunity);
            flags[0] |= grapheme_start;
            return flags;
        }
    }
#endif
    return segment_simply(text);
}

std::uint32_t upper_case(std::uint32_t code_point)
{
#ifdef CIRCLE_TEXT_SHAPING
    return static_cast<std::uint32_t>(
        u_toupper(static_cast<std::int32_t>(code_point)));
#else
    return code_point;
#endif
}

std::vector<std::uint8_t> segment_text(std::string_view text)
{
    if (text_shaping_available())
    {
        if (auto fast = segment_ascii(text))
        {
            return std::move(*fast);
        }
    }
    return segment_text_with_unicode(text);
}

} // namespace circle::detail

namespace circle::detail {

namespace {

constexpr std::size_t grapheme_window = 256;

bool is_continuation(std::string_view text, std::size_t offset)
{
    return offset < text.size() &&
           (static_cast<unsigned char>(text[offset]) & 0xc0u) == 0x80u;
}

std::size_t align_back(std::string_view text, std::size_t offset)
{
    while (offset > 0 && is_continuation(text, offset))
    {
        --offset;
    }
    return offset;
}

} // namespace

std::size_t next_grapheme(std::string_view text, std::size_t offset)
{
    if (offset >= text.size())
    {
        return text.size();
    }
    const auto begin = align_back(
        text, offset > grapheme_window ? offset - grapheme_window : 0);
    const auto end =
        std::min(text.size(), align_back(text, offset + grapheme_window));
    const auto flags = segment_text(text.substr(begin, end - begin));
    for (auto candidate = offset + 1; candidate <= end; ++candidate)
    {
        if (flags[candidate - begin] & grapheme_start)
        {
            return candidate;
        }
    }
    return end;
}

std::size_t previous_grapheme(std::string_view text, std::size_t offset)
{
    offset = std::min(offset, text.size());
    if (offset == 0)
    {
        return 0;
    }
    const auto begin = align_back(
        text, offset > grapheme_window ? offset - grapheme_window : 0);
    const auto end =
        std::min(text.size(), align_back(text, offset + grapheme_window));
    const auto flags = segment_text(text.substr(begin, end - begin));
    for (auto candidate = offset - 1; candidate > begin; --candidate)
    {
        if (flags[candidate - begin] & grapheme_start)
        {
            return candidate;
        }
    }
    return begin;
}

} // namespace circle::detail
