#pragma once

#include <circle/item.hpp>
#include <string>

namespace circle {
class window;
}

circle::tracking_ptr<circle::item> add_api_showcase(circle::item& parent,
                                                    circle::window& host);
bool exercise_api_showcase(circle::item& showcase);
void select_api_showcase_page(circle::item& showcase, int page);
void restore_demo_borders(circle::item& showcase);
bool save_demo_snapshot(circle::window& host, const std::string& path);
