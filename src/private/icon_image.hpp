#pragma once

#include <circle/color.hpp>
#include <circle/geometry.hpp>
#include <circle/utils/gfx.hpp>

#include <include/core/SkImage.h>
#include <include/core/SkRefCnt.h>

#include <string>

class SkSVGDOM;

namespace circle {
class runtime;
} // namespace circle

namespace circle::detail {

// The image of an icon as Qt's IconImage shows it: a raster image is scaled
// down, never up, to fit the icon size; an SVG image is rendered at it.
class icon_image
{
public:
    icon_image();
    ~icon_image();
    icon_image(const icon_image&) = delete;
    icon_image& operator=(const icon_image&) = delete;

    // Decodes the file again only when source or cache changed; reports a
    // resources diagnostic when it cannot be read.
    void load(const std::string& source, bool cache, runtime* services);
    bool empty() const;
    // The laid-out size for an icon of max_width x max_height, where 0 leaves
    // a dimension unbounded; empty without an image.
    size fitted_size(int max_width, int max_height) const;
    // Draws the image aspect-fitted and centred in bounds. A tint that is not
    // transparent replaces the colour of every pixel, keeping its alpha.
    void draw(gfx::context ctx, rect bounds, color tint) const;

private:
    std::string source_;
    bool cache_{true};
    sk_sp<SkImage> raster_;
    sk_sp<SkSVGDOM> vector_;
    size natural_size_;
};

} // namespace circle::detail
