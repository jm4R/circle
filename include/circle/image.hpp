#pragma once

#include <circle/item.hpp>

#include <memory>
#include <string>

namespace circle {

struct image_impl;

class image : public item
{
public: /*properties*/
    property<std::string> source;
    property<unit>
        source_width; // loaded image width  — read-only (set after load)
    property<unit>
        source_height; // loaded image height — read-only (set after load)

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

    std::unique_ptr<image_impl> impl_;
};

} // namespace circle
