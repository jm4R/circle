#pragma once

#include <circle/text.hpp>

namespace circle {

class label : public text
{
public:
    label();

protected:
    void on_theme_changed() override;
};

} // namespace circle
