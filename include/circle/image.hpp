#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/item.hpp>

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
    enum horizontal_alignment_t
    {
        align_left,
        align_right,
        align_hcenter
    };
    enum vertical_alignment_t
    {
        align_top,
        align_bottom,
        align_vcenter
    };
    enum status_t
    {
        null,
        ready,
        loading,
        error
    };

private:
    property<unit> painted_width_{0};
    property<unit> painted_height_{0};

private:
    property<unit> source_width_{0};
    property<unit> source_height_{0};
    property<status_t> status_{null};
    property<float> progress_{0};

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
    const read_only_property<status_t> status{status_};
    const read_only_property<float> progress{progress_};
    const read_only_property<unit> painted_width{painted_width_};
    const read_only_property<unit> painted_height{painted_height_};
    const read_only_property<unit> source_width{source_width_};
    const read_only_property<unit> source_height{source_height_};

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
