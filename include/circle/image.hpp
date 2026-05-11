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
    property<unit> source_width;
    property<unit> source_height;

public:
    explicit image();
    ~image();

protected:
    void draw(sdl::context ctx) override;
    void invalidate() override;

private:
    void load(sdl::context ctx);
    void apply_size_constraints();

    std::unique_ptr<image_impl> impl_;
};

} // namespace circle