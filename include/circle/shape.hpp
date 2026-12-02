#pragma once

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <circle/item.hpp>
#include <circle/shape_path.hpp>

#include <memory>
#include <vector>

namespace circle {

struct shape_impl;

class CIRCLE_API shape : public item
{
public:
    property<std::vector<shape_path>> paths;
    property<bool> antialiasing{true};

public:
    shape();
    ~shape() override;

    rect bounding_rect() const;

protected:
    void draw(gfx::context ctx) override;

private:
    void rebuild_paths();

    std::unique_ptr<shape_impl> impl_;
};

} // namespace circle
