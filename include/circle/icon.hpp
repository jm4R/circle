#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <string>

namespace circle {

// The QML icon value type shown by buttons: an image file fitted within
// width x height (0 leaves a dimension unbounded) and optionally tinted.
class CIRCLE_API icon
{
public: /*properties*/
    // Qt looks a name up in the platform icon theme first. Circle has no
    // icon theme, so a name never resolves and source is shown instead.
    property<std::string> name;
    // A raster file that image can show, or an SVG file when Circle was
    // built against a Skia install with its SVG module (see roadmap).
    property<std::string> source;
    property<int> width{0};
    property<int> height{0};
    // Replaces the colour of every pixel while keeping its alpha; transparent
    // shows the image's own colours.
    property<circle::color> color{circle::color(0, 0, 0, 0)};
    // Shares decoded raster pixels through runtime::images().
    property<bool> cache{true};

public: /*signals*/
    signal<const icon&> value_changed;

public:
    explicit icon();
};

} // namespace circle
