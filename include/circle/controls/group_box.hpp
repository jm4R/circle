#pragma once

#include <circle/export.hpp>

#include <circle/controls/frame.hpp>

#include <string>

namespace circle {

class CIRCLE_API group_box : public frame
{
public: /*properties*/
    property<std::string> title;

public:
    group_box();

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    // Like Qt's topPadding, the content starts below the title's height.
    unit default_top_padding() const override;
    unit minimum_content_width() const override;

private:
    unit title_height() const;
};

} // namespace circle
