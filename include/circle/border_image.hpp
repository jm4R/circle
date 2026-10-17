#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

#include <memory>
#include <string>

namespace circle {

struct border_image_impl;

class CIRCLE_API border_image : public item
{
public:
    enum class tile_mode_t
    {
        stretch,
        repeat,
        round
    };

public: /*properties*/
    property<std::string> source;
    property<int> border_left{0};
    property<int> border_top{0};
    property<int> border_right{0};
    property<int> border_bottom{0};
    property<tile_mode_t> horizontal_tile_mode{tile_mode_t::stretch};
    property<tile_mode_t> vertical_tile_mode{tile_mode_t::stretch};
    property<bool> smooth{true};
    property<unit>
        source_width; // loaded image width  — read-only (set after load)
    property<unit>
        source_height; // loaded image height — read-only (set after load)

public:
    explicit border_image();
    ~border_image();

protected:
    void polish() override;
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    void load(gfx::context ctx);

    std::unique_ptr<border_image_impl> impl_;
};

} // namespace circle
