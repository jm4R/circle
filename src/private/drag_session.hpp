#pragma once

#include <circle/drag.hpp>
#include <circle/drop_area.hpp>

#include <string>
#include <vector>

namespace circle {
class scene;
}

namespace circle::detail {

class drag_session
{
public:
    drag_session(scene& owner, const item* excluded);

    void move(point scene_position, const drag_event& prototype);
    drop_action drop(point scene_position, const drag_event& prototype);
    void leave();
    item_ptr target() const;

private:
    std::vector<tracking_ptr<drop_area>> drop_areas_at(point position) const;
    bool excluded(const item& candidate) const;

    scene& owner_;
    const item* excluded_;
    tracking_ptr<drop_area> target_;
};

class external_drop
{
public:
    explicit external_drop(scene& owner);

    void move(point position);
    void add_file(const std::string& path, point position);
    void add_text(const std::string& text, point position);
    void finish();

private:
    drag_event prototype() const;

    drag_session session_;
    mime_data_map data_;
    point position_;
};

drag_event make_local_event(const item& receiver, point scene_position,
                            const drag_event& prototype);
std::string file_url(const std::string& path);

} // namespace circle::detail
