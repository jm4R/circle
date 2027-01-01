#pragma once

#include <circle/export.hpp>

#include <circle/reactive/property.hpp>

namespace circle {

// OpenType weights with the names of QML Font. Other values from 1 to 1000 are
// allowed too.
enum class font_weight
{
    thin = 100,
    extra_light = 200,
    light = 300,
    normal = 400,
    medium = 500,
    demi_bold = 600,
    bold = 700,
    extra_bold = 800,
    black = 900,
};

class CIRCLE_API font
{
public:
    enum capitalization_t
    {
        mixed_case,
        all_uppercase,
        all_lowercase,
        capitalize,
        // small_caps // not supported
    };

    enum hinting_t
    {
        hinting_normal,
        hinting_light,
        hinting_mono,
        hinting_none,
    };

public: /*properties*/
    property<std::string> family;
    property<bool> italic;
    property<bool> underline;
    property<bool> strikeout;
    property<bool> bold;
    property<capitalization_t> capitalization{mixed_case};
    property<font_weight> weight{font_weight::normal};
    property<int> point_size{10}; // typographic points (converted at 96 DPI)
    property<int> pixel_size{
        -1}; // pixels directly; overrides point_size if > 0

public: /*signals*/
    signal<const font&> value_changed;

public:
    explicit font();
};

} // namespace circle
