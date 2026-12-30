#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>

#include <memory>
#include <string>

namespace circle {

struct image_impl;

class CIRCLE_API image : public item
{
public:
    enum fill_mode_t
    {
        stretch,
        preserve_aspect_fit,
        preserve_aspect_crop,
        tile,
        tile_vertically,
        tile_horizontally,
        pad
    };
    // The names hide circle::alignment_flag in derived components, so the
    // values match it, as in Qt, and also work as layout hints.
    enum horizontal_alignment_t : std::uint32_t
    {
        align_left = circle::align_left,
        align_right = circle::align_right,
        align_hcenter = circle::align_hcenter
    };
    enum vertical_alignment_t : std::uint32_t
    {
        align_top = circle::align_top,
        align_bottom = circle::align_bottom,
        align_vcenter = circle::align_vcenter
    };
    friend constexpr std::uint32_t operator|(horizontal_alignment_t lhs,
                                             vertical_alignment_t rhs)
    {
        return static_cast<std::uint32_t>(lhs) |
               static_cast<std::uint32_t>(rhs);
    }
    friend constexpr std::uint32_t operator|(vertical_alignment_t lhs,
                                             horizontal_alignment_t rhs)
    {
        return rhs | lhs;
    }
    enum status_t
    {
        null,
        ready,
        loading,
        error
    };

public: /*properties*/
    property<std::string> source;
    property<fill_mode_t> fill_mode{stretch};
    property<horizontal_alignment_t> horizontal_alignment{align_hcenter};
    property<vertical_alignment_t> vertical_alignment{align_vcenter};
    property<bool> smooth{true};
    // Decodes on a worker thread; the item shows nothing until ready.
    property<bool> asynchronous{false};
    // Shares decoded pixels through runtime::images().
    property<bool> cache{true};
    readonly_property<status_t, image> status{null};
    readonly_property<float, image> progress{0};
    readonly_property<unit, image> painted_width{0};
    readonly_property<unit, image> painted_height{0};
    readonly_property<unit, image> source_width{0};
    readonly_property<unit, image> source_height{0};

public:
    explicit image();
    ~image();
    bool is_texture_provider() const override { return true; }
    gfx::texture texture(gfx::context ctx) override;

protected:
    void polish() override;
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    void load(gfx::context ctx);
    void start_loading();
    // Publishes impl_->image (null on failure) and the matching status.
    void publish_loaded();
    void update_implicit_size();
    void update_painted_size();

    std::unique_ptr<image_impl> impl_;
};

} // namespace circle
