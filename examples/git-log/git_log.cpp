// Shows the history of a git repository with its branches: a list_view that
// draws the graph with a canvas in each row, a history read on a background
// thread, a folder_dialog and bindings between the list and the details.
//
// circle-git-log [path of a repository]

#include "git_history.hpp"

#include <circle/all.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

using namespace circle;

namespace {

constexpr unit row_height = 28;
constexpr unit lane_width = 16;
constexpr int maximum_lanes = 12;

color lane_color(int lane)
{
    static constexpr std::array colors{
        color{0x2f81f7}, color{0xe5534b}, color{0x3fa45b}, color{0xa371f7},
        color{0xd9822b}, color{0x1b9aaa}, color{0xdb61a2}};
    return colors[static_cast<std::size_t>(lane) % colors.size()];
}

const commit& shown(const commit_ptr& value)
{
    static const commit nothing;
    return value ? *value : nothing;
}

// The label of a remote branch or a tag without what git puts before it.
std::string ref_label(std::string ref)
{
    for (const std::string prefix : {"HEAD -> ", "tag: "})
    {
        if (ref.starts_with(prefix))
        {
            ref.erase(0, prefix.size());
        }
    }
    return ref;
}

void draw_graph(context_2d& paint, const commit& value, color background)
{
    const auto center = [](int lane) {
        return (static_cast<float>(lane) + 0.5f) * lane_width;
    };
    constexpr float middle = row_height / 2;
    paint.line_width = 2;
    for (const auto& line : value.lines)
    {
        if (std::max(line.from, line.to) >= maximum_lanes)
        {
            continue;
        }
        const bool above = line.where == graph_line::part::above_commit;
        const bool below = line.where == graph_line::part::below_commit;
        // Beyond the row, so that no seam shows where two rows meet.
        const float top = below ? middle : -0.5f;
        const float bottom = above ? middle : row_height + 0.5f;
        const float turn = (top + bottom) / 2;
        // A line to the side has the color of the lane that it joins.
        paint.stroke_style = lane_color(std::max(line.from, line.to));
        paint.begin_path();
        paint.move_to(center(line.from), top);
        paint.bezier_curve_to(center(line.from), turn, center(line.to), turn,
                              center(line.to), bottom);
        paint.stroke();
    }
    const auto dot = [&](float radius, color fill) {
        paint.fill_style = fill;
        paint.begin_path();
        paint.arc(center(value.lane), middle, radius, 0,
                  2 * std::numbers::pi_v<float>);
        paint.fill();
    };
    if (value.lane >= maximum_lanes)
    {
        return;
    }
    dot(5, lane_color(value.lane));
    // A merge is a ring.
    if (value.parents.size() > 1)
    {
        dot(2.5f, background);
    }
}

} // namespace

COMPONENT(rectangle, ref_badge)
{
    property<std::string> text;
    property<int> lane{0};

    BODY(ref_badge)
    {
        obj.color = BIND((root->lane, lane), lane_color(lane));
        obj.radius = 4;
        CHILD(label, caption)
        {
            anchors.center_in(parent);
            obj.text = BIND_EQ(root->text);
            obj.color = white;
            obj.font.pixel_size = 11;
        }
        obj.implicit_width = BIND((caption->implicit_width, width), width + 10);
        obj.implicit_height = 18;
    }
};

COMPONENT(item, commit_row)
{
    property<commit_ptr> data;
    property<int> lanes{1};
    trackable<vector_model<std::string>> refs;

    DECLARE(canvas, graph);

    BODY(commit_row)
    {
        obj.implicit_height = row_height;
        obj.data.value_changed() += [root]() mutable {
            auto names = shown(*root->data).refs;
            std::ranges::transform(names, names.begin(), ref_label);
            root->refs->reset(std::move(names));
            root->graph->request_paint();
        };

        CHILD(row_layout, columns)
        {
            anchors.fill(parent);
            anchors.right_margin = 12;
            obj.spacing = 8;

            CHILD(canvas, graph)
            {
                obj.layout().preferred_width =
                    BIND((root->lanes, lanes),
                         lane_width * std::clamp(lanes, 1, maximum_lanes));
                obj.layout().preferred_height = row_height;
                obj.paint += [root](context_2d& paint) {
                    draw_graph(paint, shown(*root->data),
                               root->resolved_theme().surface);
                };
            }
            CHILDREN(root->refs, ref_badge)
            {
                obj.layout().alignment = align_vcenter;
                obj.text = BIND_EQ(model);
                obj.lane = BIND((root->data, data), shown(data).lane);
            };
            CHILD(label, subject)
            {
                obj.layout().fill_width = true;
                obj.layout().alignment = align_vcenter;
                obj.elide = text::elide_right;
                obj.text = BIND((root->data, data), shown(data).subject);
            }
            CHILD(label, author)
            {
                obj.layout().preferred_width = 130;
                obj.layout().alignment = align_vcenter;
                obj.elide = text::elide_right;
                obj.text = BIND((root->data, data), shown(data).author);
            }
            CHILD(label, date)
            {
                obj.layout().preferred_width = 80;
                obj.layout().alignment = align_vcenter;
                obj.text = BIND((root->data, data), shown(data).date);
            }
        }
    }
};

COMPONENT(item, git_log)
{
    property<std::string> repository;
    property<bool> dark_theme{false};
    property<commit_ptr> selected;
    property<int> lanes{1};
    trackable<vector_model<commit_ptr>> commits;

private:
    DECLARE(label, status);
    DECLARE(text_field, search);
    DECLARE(list_view<commit_ptr>, history);
    DECLARE(folder_dialog, folders);

    task_handle reading;

    void read()
    {
        auto* services = runtime::current();
        status->text = "Reading " + *repository + "…";
        auto result = std::make_shared<git_history>();
        reading.cancel();
        reading = services->run_in_background(
            [result, path = *repository](const task_cancellation&) {
                *result = read_history(path);
            },
            [result, root = tracking_from_this<git_log>()]() mutable {
                if (root)
                {
                    root->show(std::move(*result));
                }
            });
    }

    void show(git_history value)
    {
        const auto count = value.commits.size();
        lanes = value.lanes;
        commits->reset(std::move(value.commits));
        history->position_view_at_beginning();
        // A reset leaves the current row, which would be another commit now.
        history->current_index = count > 0 ? 0 : -1;
        select(*history->current_index);
        status->text = value.error.empty()
                           ? *repository + " — " + std::to_string(count) +
                                 (count == 1 ? " commit" : " commits")
                           : value.error;
    }

    void select(int index)
    {
        selected = index >= 0 && index < commits->size() ? commits->at(index)
                                                         : commit_ptr{};
    }

    // The next commit after the current one, around the end, whose subject,
    // author or hash has the text.
    void find_next()
    {
        const auto& wanted = *search->text;
        const int count = commits->size();
        for (int step = 1; !wanted.empty() && step <= count; ++step)
        {
            const int index = (*history->current_index + step) % count;
            const auto& candidate = shown(commits->at(index));
            if (candidate.subject.find(wanted) != std::string::npos ||
                candidate.author.find(wanted) != std::string::npos ||
                candidate.hash.starts_with(wanted))
            {
                history->current_index = index;
                return;
            }
        }
    }

public:
    BODY(git_log)
    {
        CHILD(folder_dialog, folders)
        {
            obj.title = "Choose a git repository";
            obj.accepted += [root]() mutable {
                root->repository = *root->folders->selected_folder;
            };
        }
        CHILD(column_layout, shell)
        {
            anchors.fill(parent);
            anchors.margins = 12;
            obj.spacing = 10;

            CHILD(row_layout, toolbar)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = false;
                obj.spacing = 8;
                CHILD(button, open)
                {
                    obj.text = "Open…";
                    obj.clicked += SLOT
                    {
                        root->folders->current_folder = *root->repository;
                        root->folders->open();
                    };
                }
                CHILD(label, status)
                {
                    obj.layout().fill_width = true;
                    obj.layout().alignment = align_vcenter;
                    obj.elide = text::elide_middle;
                }
                CHILD(text_field, search)
                {
                    obj.layout().preferred_width = 220;
                    obj.placeholder_text = "Find, Enter for next";
                    obj.accepted += SLOT
                    {
                        root->find_next();
                    };
                }
                CHILD(switch_control, theme_switch)
                {
                    obj.text = "Dark";
                    obj.checked = BIND_EQ(root->dark_theme);
                    obj.toggled += [root, self = &obj]() mutable {
                        root->dark_theme = *self->checked;
                    };
                }
            }

            CHILD(frame, history_frame)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = true;
                obj.padding = 1;
                CHILD(list_view<commit_ptr>, history)
                {
                    anchors.fill(parent);
                    obj.clip = true;
                    obj.cell_size = row_height;
                    obj.highlight_move_duration = 0;
                    obj.active_focus_on_tab = true;
                    obj.set_highlight<highlight>();
                    obj.template set_delegate<commit_row>(
                        [root](commit_row& row, property<int>& index,
                               property<commit_ptr>& data) {
                            row.lanes = BIND_EQ(root->lanes);
                            row.data = BIND_EQ(data);
                            row.add<tap_handler>()->tapped +=
                                [root, &index]() mutable {
                                    root->history->current_index = *index;
                                    root->history->force_active_focus();
                                };
                        });
                    obj.set_model(root->commits);
                    obj.current_index.value_changed() +=
                        [root](int index) mutable { root->select(index); };
                    CHILD(scroll_indicator, position)
                    {
                    }
                    obj.template attached<scroll_indicator_attached>()
                        .vertical = position;
                }
            }

            CHILD(pane, details)
            {
                obj.layout().fill_width = true;
                obj.layout().preferred_height = 150;
                obj.padding = 0;
                CHILD(column_layout, lines)
                {
                    anchors.fill(parent);
                    obj.spacing = 6;
                    CHILD(label, title)
                    {
                        obj.layout().fill_width = true;
                        obj.font.weight = font_weight::bold;
                        obj.elide = text::elide_right;
                        obj.text =
                            BIND((root->selected, it), shown(it).subject);
                    }
                    CHILD(row_layout, origin)
                    {
                        obj.layout().fill_width = true;
                        obj.layout().fill_height = false;
                        obj.spacing = 8;
                        CHILD(label, hash)
                        {
                            obj.layout().alignment = align_vcenter;
                            obj.text =
                                BIND((root->selected, it),
                                     it ? it->hash.substr(0, 12) + " by " +
                                              it->author + ", " + it->date
                                        : std::string{});
                        }
                        CHILD(tool_button, copy)
                        {
                            obj.text = "Copy hash";
                            obj.visible =
                                BIND((root->selected, it), it != nullptr);
                            obj.clicked += SLOT
                            {
                                root->scene()->set_clipboard_text(
                                    shown(*root->selected).hash);
                            };
                        }
                    }
                    CHILD(scroll_area, message)
                    {
                        obj.layout().fill_width = true;
                        obj.layout().fill_height = true;
                        CHILD(text_area, body)
                        {
                            obj.read_only = true;
                            obj.wrap_mode = text_edit::word_wrap;
                            obj.text =
                                BIND((root->selected, it), shown(it).body);
                        }
                    }
                }
            }
        }
        obj.repository.value_changed() += [root]() mutable { root->read(); };
    }

private:
    struct highlight : rectangle
    {
    protected:
        void on_theme_changed() override { color = resolved_theme().selection; }
    };
};

int main(int argc, char* argv[])
{
    application app;
    circle::window main_window{980, 680};
    main_window.title = "git log";
    auto view = main_window.content_item()->add<git_log>();
    view->anchors.fill(view->parent());
    view->dark_theme.value_changed() += [&](bool dark) {
        main_window.theme = dark ? dark_theme() : light_theme();
    };
    const std::filesystem::path path =
        argc > 1 ? argv[1] : std::filesystem::current_path();
    view->repository = std::filesystem::absolute(path).string();
    main_window.show();
    return app.exec();
}
