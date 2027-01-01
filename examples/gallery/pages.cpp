#include "pages.hpp"

#include <array>
#include <cmath>
#include <numbers>

using namespace circle;

namespace {

using strings = std::vector<std::string>;

template <typename Button>
void common_button_options(workbench& bench, Button& it)
{
    bench.text("text", it.text);
    bench.flag("enabled", it.enabled);
    bench.event("clicked", it.clicked);
    bench.event("press_and_hold", it.press_and_hold);
}

void build_button(workbench& bench)
{
    auto it = bench.show<button>("button", "save");
    common_button_options(bench, *it);
    bench.flag("highlighted", it->highlighted);
    bench.flag("flat", it->flat);
    bench.flag("checkable", it->checkable);
    bench.flag("checked", it->checked);
    bench.flag("auto_repeat", it->auto_repeat);
    it->text = "&Save";
    it->highlighted = true;
    bench.add_line("save->clicked += [] { /* ... */ };");
}

void build_tool_button(workbench& bench)
{
    auto it = bench.show<tool_button>("tool_button", "bold");
    common_button_options(bench, *it);
    bench.flag("checkable", it->checkable);
    bench.flag("checked", it->checked);
    it->text = "Bold";
    it->checkable = true;
}

void build_check_box(workbench& bench)
{
    auto it = bench.show<check_box>("check_box", "updates");
    common_button_options(bench, *it);
    bench.event("toggled", it->toggled);
    bench.flag("tristate", it->tristate);
    bench.choice(
        "check_state", it->check_state,
        {{"check_state::unchecked", check_state::unchecked},
         {"check_state::partially_checked", check_state::partially_checked},
         {"check_state::checked", check_state::checked}});
    it->text = "Install updates";
    it->check_state = check_state::checked;
}

void build_radio_button(workbench& bench)
{
    auto group = bench.show<column>("column", "sizes");
    bench.number("spacing", group->spacing, 0, 40);
    group->spacing = 8;
    for (const std::string text : {"Small", "Medium", "Large"})
    {
        auto it = group->add<radio_button>();
        it->text = text;
        it->checked = text == "Medium";
        it->clicked += [&bench, text] { bench.report(text + " clicked"); };
    }
    // Radio buttons of one parent exclude each other.
    bench.add_line(
        "for (const char* text : {\"Small\", \"Medium\", \"Large\"})\n"
        "{\n"
        "    auto size = sizes->add<circle::radio_button>();\n"
        "    size->text = text;\n"
        "}");
}

void build_switch(workbench& bench)
{
    auto it = bench.show<switch_control>("switch_control", "wifi");
    common_button_options(bench, *it);
    bench.event("toggled", it->toggled);
    bench.flag("checked", it->checked);
    it->text = "Wi-Fi";
    it->checked = true;
}

void build_slider(workbench& bench)
{
    auto it = bench.show<slider>("slider", "volume");
    bench.number("from", it->from, -1000, 1000);
    bench.number("to", it->to, -1000, 1000);
    bench.number("value", it->value, -1000, 1000, 0.1);
    bench.number("step_size", it->step_size, 0, 100);
    bench.choice("snap_mode", it->snap_mode,
                 {{"slider::no_snap", slider::no_snap},
                  {"slider::snap_always", slider::snap_always},
                  {"slider::snap_on_release", slider::snap_on_release}});
    bench.choice("orientation", it->orientation,
                 {{"orientation::horizontal", orientation::horizontal},
                  {"orientation::vertical", orientation::vertical}});
    bench.flag("live", it->live);
    bench.flag("enabled", it->enabled);
    bench.event("moved", it->moved);
    it->to = 100;
    it->value = 40;
}

void build_dial(workbench& bench)
{
    auto it = bench.show<dial>("dial", "gain");
    bench.number("from", it->from, -1000, 1000);
    bench.number("to", it->to, -1000, 1000);
    bench.number("value", it->value, -1000, 1000, 0.1);
    bench.number("step_size", it->step_size, 0, 100);
    bench.choice("input_mode", it->input_mode,
                 {{"dial::circular", dial::circular},
                  {"dial::horizontal", dial::horizontal},
                  {"dial::vertical", dial::vertical}});
    bench.number("start_angle", it->start_angle, -360, 360, 10);
    bench.number("end_angle", it->end_angle, -360, 360, 10);
    bench.flag("wrap", it->wrap);
    bench.flag("enabled", it->enabled);
    bench.event("moved", it->moved);
    it->to = 11;
    it->value = 7;
}

void build_spin_box(workbench& bench)
{
    auto it = bench.show<spin_box>("spin_box", "copies");
    bench.number("from", it->from, -1000, 1000);
    bench.number("to", it->to, -1000, 1000);
    bench.number("value", it->value, -1000, 1000);
    bench.number("step_size", it->step_size, 1, 100);
    bench.flag("editable", it->editable);
    bench.flag("wrap", it->wrap);
    bench.flag("wheel_enabled", it->wheel_enabled);
    bench.flag("enabled", it->enabled);
    bench.event("value_modified", it->value_modified);
    it->from = 1;
    it->editable = true;
}

void build_double_spin_box(workbench& bench)
{
    auto it = bench.show<double_spin_box>("double_spin_box", "price");
    bench.number("from", it->from, -1000, 1000, 0.01);
    bench.number("to", it->to, -1000, 1000, 0.01);
    bench.number("value", it->value, -1000, 1000, 0.01);
    bench.number("step_size", it->step_size, 0.01, 100, 0.01);
    bench.number("decimals", it->decimals, 0, 6);
    bench.flag("editable", it->editable);
    bench.flag("enabled", it->enabled);
    bench.event("value_modified", it->value_modified);
    it->value = 9.5;
    it->step_size = 0.25;
    it->editable = true;
}

void build_progress_bar(workbench& bench)
{
    auto it = bench.show<progress_bar>("progress_bar", "download");
    bench.number("from", it->from, -1000, 1000);
    bench.number("to", it->to, -1000, 1000);
    bench.number("value", it->value, -1000, 1000, 0.05);
    bench.flag("indeterminate", it->indeterminate);
    bench.flag("enabled", it->enabled);
    it->value = 0.6f;
}

void build_busy_indicator(workbench& bench)
{
    auto it = bench.show<busy_indicator>("busy_indicator", "busy");
    bench.flag("running", it->running);
}

template <typename Field>
void common_field_options(workbench& bench, Field& it)
{
    bench.number("width", it.width, 40, 600, 10);
    bench.text("placeholder_text", it.placeholder_text);
    bench.text("text", it.text);
    bench.flag("read_only", it.read_only);
    bench.flag("enabled", it.enabled);
    bench.event("editing_finished", it.editing_finished);
    it.width = 240;
}

void build_text_field(workbench& bench)
{
    auto it = bench.show<text_field>("text_field", "name");
    common_field_options(bench, *it);
    bench.number("maximum_length", it->maximum_length, 0, 32767);
    bench.choice("horizontal_alignment", it->horizontal_alignment,
                 {{"align_left", align_left},
                  {"align_hcenter", align_hcenter},
                  {"align_right", align_right}});
    bench.choice("echo_mode", it->echo_mode,
                 {{"text_input::normal", text_input::normal},
                  {"text_input::password", text_input::password}});
    bench.text("input_mask", it->input_mask);
    bench.event("accepted", it->accepted);
    it->placeholder_text = "Your name";
}

void build_password_field(workbench& bench)
{
    auto it = bench.show<password_field>("password_field", "secret");
    common_field_options(bench, *it);
    bench.event("accepted", it->accepted);
    it->placeholder_text = "Password";
}

void build_text_area(workbench& bench)
{
    auto it = bench.show<text_area>("text_area", "notes");
    common_field_options(bench, *it);
    bench.number("height", it->height, 40, 400, 10);
    bench.choice("wrap_mode", it->wrap_mode,
                 {{"text_edit::no_wrap", text_edit::no_wrap},
                  {"text_edit::word_wrap", text_edit::word_wrap},
                  {"text_edit::wrap_anywhere", text_edit::wrap_anywhere},
                  {"text_edit::wrap", text_edit::wrap}});
    it->width = 320;
    it->height = 130;
    it->wrap_mode = text_edit::word_wrap;
    it->text = "Several lines with selection, undo and a context menu.\n\n"
               "Try double-click, Ctrl+Z or the right button.";
}

void build_combo_box(workbench& bench)
{
    auto it = bench.show<combo_box>("combo_box", "fruit");
    bench.add_line(
        "fruit->model = std::vector<std::string>{\"Apple\", \"Banana\", "
        "\"Cherry\"};");
    it->model = strings{"Apple", "Banana", "Cherry"};
    bench.number("current_index", it->current_index, -1, 2);
    bench.flag("editable", it->editable);
    bench.flag("enabled", it->enabled);
    it->activated += [&bench](int index) {
        bench.report("activated " + std::to_string(index));
    };
    bench.event("accepted", it->accepted);
}

void build_list_view(workbench& bench)
{
    auto it =
        bench.show<list_view<std::string>>("list_view<std::string>", "cities");
    bench.number("width", it->width, 50, 600, 10);
    bench.number("height", it->height, 50, 400, 10);
    bench.number("spacing", it->spacing, 0, 40);
    bench.choice("orientation", it->orientation,
                 {{"orientation::vertical", orientation::vertical},
                  {"orientation::horizontal", orientation::horizontal}});
    bench.flag("key_navigation_wraps", it->key_navigation_wraps);
    bench.flag("clip", it->clip);
    it->width = 220;
    it->height = 190;
    it->clip = true;
    strings names;
    for (const char* name : {"Amsterdam", "Berlin", "Copenhagen", "Dublin",
                             "Edinburgh", "Florence", "Geneva", "Helsinki",
                             "Istanbul", "Kraków", "Lisbon", "Madrid"})
    {
        names.emplace_back(name);
    }
    it->set_highlight<rectangle>()->color = color{47, 129, 247, 70};
    it->set_delegate<item>([list = it.get()](item& row, property<int>& index,
                                             property<std::string>& name) {
        auto caption = row.add<label>();
        caption->x = 10;
        caption->y = 6;
        caption->text = BIND_EQ(name);
        row.implicit_width = BIND((caption->width, width), width + 20);
        row.implicit_height = 30;
        row.add<tap_handler>()->tapped += [list, &index] {
            list->current_index = *index;
            list->force_active_focus();
        };
    });
    it->set_model(bench.keep<vector_model<std::string>>(std::move(names)));
    it->current_index.value_changed() += [&bench](int index) {
        bench.report("current_index " + std::to_string(index));
    };
    bench.add_line(
        "cities->set_highlight<circle::rectangle>()->color = circle::color{47, "
        "129, 247, 70};\n"
        "cities->set_delegate<circle::label>([](circle::label& row, "
        "circle::property<int>&, circle::property<std::string>& name) {\n"
        "    row.text = BIND_EQ(name);\n"
        "});\n"
        "// A circle::vector_model<std::string> that outlives the view.\n"
        "cities->set_model(names);");
}

color swatch_color(int hue)
{
    return {static_cast<std::uint8_t>(hue * 5),
            static_cast<std::uint8_t>(160 - hue),
            static_cast<std::uint8_t>(230 - hue * 3)};
}

void build_grid_view(workbench& bench)
{
    auto it = bench.show<grid_view<int>>("grid_view<int>", "swatches");
    bench.number("width", it->width, 50, 600, 10);
    bench.number("height", it->height, 50, 400, 10);
    bench.number("cell_width", it->cell_width, 20, 200);
    bench.number("cell_height", it->cell_height, 20, 200);
    bench.flag("clip", it->clip);
    it->width = 300;
    it->height = 200;
    it->cell_width = it->cell_height = 60;
    it->clip = true;
    // Like in QML, a delegate has its own size.
    it->set_delegate<item>(
        [view = it.get()](item& cell, property<int>&, property<int>& hue) {
            cell.width = BIND_EQ(view->cell_width);
            cell.height = BIND_EQ(view->cell_height);
            auto tile = cell.add<rectangle>();
            tile->anchors.fill(tile->parent());
            tile->anchors.margins = 4;
            tile->radius = 8;
            tile->color = BIND((hue, h), swatch_color(h));
        });
    std::vector<int> hues;
    for (int hue = 0; hue < 50; ++hue)
    {
        hues.push_back(hue);
    }
    it->set_model(bench.keep<vector_model<int>>(std::move(hues)));
    bench.add_line(
        "swatches->set_delegate<circle::rectangle>([](circle::rectangle& cell, "
        "circle::property<int>&, circle::property<int>& hue) {\n"
        "    cell.width = cell.height = 52;\n"
        "    cell.opacity = BIND((hue, h), h / 50.0f);\n"
        "});\n"
        "// A circle::vector_model<int> that outlives the view.\n"
        "swatches->set_model(hues);");
}

// A cell of the table with a border below.
struct text_cell : rectangle
{
    property<std::string> text;

    text_cell()
    {
        auto caption = add<label>();
        caption->x = 8;
        caption->y = 6;
        caption->text = BIND_EQ(text);
        implicit_width = BIND((caption->implicit_width, width), width + 24);
        implicit_height = 30;
        attached<table_cell_state>().selected.connect([this] { restyle(); });
        attached<table_cell_state>().current.connect([this] { restyle(); });
    }

protected:
    void on_theme_changed() override { restyle(); }

private:
    void restyle()
    {
        const auto& state = attached<table_cell_state>();
        const auto palette = resolved_theme();
        color = *state.selected || *state.current ? palette.selection
                                                  : palette.surface;
    }
};

void build_table_view(workbench& bench)
{
    auto it = bench.show<table_view<std::string>>("table_view<std::string>",
                                                  "planets");
    bench.number("width", it->width, 50, 600, 10);
    bench.number("height", it->height, 50, 400, 10);
    bench.number("column_spacing", it->column_spacing, 0, 20);
    bench.number("row_spacing", it->row_spacing, 0, 20);
    bench.flag("resizable_columns", it->resizable_columns);
    bench.flag("select_by_mouse", it->select_by_mouse);
    bench.choice(
        "selection_behavior", it->selection_behavior,
        {{"table_view_base::select_cells", table_view_base::select_cells},
         {"table_view_base::select_rows", table_view_base::select_rows},
         {"table_view_base::select_columns", table_view_base::select_columns},
         {"table_view_base::selection_disabled",
          table_view_base::selection_disabled}});
    bench.flag("clip", it->clip);
    bench.event("selection_changed", it->selection_changed);
    it->width = 280;
    it->height = 190;
    it->clip = true;
    it->resizable_columns = true;
    it->select_by_mouse = true;
    it->row_spacing = it->column_spacing = 1;
    auto rows = bench.keep<vector_table_model<std::string>>(3);
    for (const auto& row :
         std::vector<strings>{{"Mercury", "4 879 km", "0 moons"},
                              {"Venus", "12 104 km", "0 moons"},
                              {"Earth", "12 756 km", "1 moon"},
                              {"Mars", "6 792 km", "2 moons"},
                              {"Jupiter", "142 984 km", "97 moons"},
                              {"Saturn", "120 536 km", "274 moons"},
                              {"Uranus", "51 118 km", "28 moons"},
                              {"Neptune", "49 528 km", "16 moons"}})
    {
        rows->append_row(row);
    }
    it->set_delegate<text_cell>(
        [](text_cell& cell, property<int>&, property<int>&,
           property<std::string>& value) { cell.text = BIND_EQ(value); });
    it->set_model(rows);
    it->set_editor<text_field>(
        [](text_field& editor, const std::string& value) {
            editor.text = value;
            editor.select_all();
        },
        [rows](table_cell cell, text_field& editor) {
            rows->set(cell.row, cell.column, *editor.text);
        });
    bench.add_line(
        "planets->set_delegate<circle::label>([](circle::label& cell, "
        "circle::property<int>&, circle::property<int>&, "
        "circle::property<std::string>& value) {\n"
        "    cell.text = BIND_EQ(value);\n"
        "});\n"
        "// A circle::vector_table_model<std::string> that outlives the view.\n"
        "planets->set_model(rows);");
}

void build_tree_view(workbench& bench)
{
    auto it =
        bench.show<tree_view<std::string>>("tree_view<std::string>", "files");
    bench.number("width", it->width, 50, 600, 10);
    bench.number("height", it->height, 50, 400, 10);
    bench.number("indentation", it->indentation, 0, 60);
    bench.flag("clip", it->clip);
    it->width = 260;
    it->height = 200;
    it->clip = true;
    auto nodes = bench.keep<vector_tree_model<std::string>>(1);
    const auto source = nodes->append(root_node, {"src"});
    nodes->append(source, {"item.cpp"});
    const auto controls = nodes->append(source, {"controls"});
    nodes->append(controls, {"button.cpp"});
    nodes->append(controls, {"slider.cpp"});
    nodes->append(nodes->append(root_node, {"docs"}), {"user-guide.md"});
    nodes->append(root_node, {"README.md"});
    it->set_model(nodes);
    it->expand(0);
    it->expanded +=
        [&bench](int row) { bench.report("expanded " + std::to_string(row)); };
    it->collapsed +=
        [&bench](int row) { bench.report("collapsed " + std::to_string(row)); };
    bench.add_line(
        "// A circle::vector_tree_model<std::string> that outlives the view.\n"
        "files->set_model(nodes);\n"
        "files->expand(0);");
}

void build_tab_bar(workbench& bench)
{
    auto it = bench.show<tab_bar>("tab_bar", "tabs");
    it->add_tab("Home");
    it->add_tab("Discover");
    it->add_tab("Activity");
    bench.add_line("tabs->add_tab(\"Home\");\n"
                   "tabs->add_tab(\"Discover\");\n"
                   "tabs->add_tab(\"Activity\");");
    bench.number("width", it->width, 60, 600, 10);
    it->width = 320;
    bench.number("current_index", it->current_index, 0, 2);
    bench.number("spacing", it->spacing, 0, 40);
    bench.choice("position", it->position,
                 {{"tab_bar::header", tab_bar::header},
                  {"tab_bar::footer", tab_bar::footer}});
    bench.flag("enabled", it->enabled);
    it->activated += [&bench](int index) {
        bench.report("activated " + std::to_string(index));
    };
}

// A button for the pages whose control opens above the others.
template <typename Popup>
tracking_ptr<button> add_opener(Popup& target, const std::string& text)
{
    auto opener = target.parent()->template add<button>();
    opener->text = text;
    opener->anchors.center_in(opener->parent());
    return opener;
}

void build_menu(workbench& bench)
{
    auto it = bench.show<menu>("menu", "edit");
    bench.number("width", it->width, 60, 400, 10);
    bench.flag("enabled", it->enabled);
    for (const std::string text : {"Undo", "Cut", "Copy", "Paste"})
    {
        it->add_item(text)->triggered +=
            [&bench, text] { bench.report(text + " triggered"); };
        if (text == "Undo")
        {
            it->add<menu_separator>();
        }
    }
    auto find = it->add<menu>();
    find->title = "Find";
    find->add_item("Next");
    find->add_item("Previous");
    auto opener = add_opener(*it, "Open the menu");
    opener->clicked +=
        [it, self = opener.get()]() mutable { it->open_below(*self); };
    bench.add_line("edit->add_item(\"Undo\")->triggered += [] { /* ... */ };\n"
                   "edit->add<circle::menu_separator>();\n"
                   "auto find = edit->add<circle::menu>();\n"
                   "find->title = \"Find\";\n"
                   "find->add_item(\"Next\");\n"
                   "edit->open_below(*button);");
}

void build_menu_bar(workbench& bench)
{
    auto it = bench.show<menu_bar>("menu_bar", "bar");
    bench.number("width", it->width, 100, 600, 10);
    bench.number("spacing", it->spacing, 0, 40);
    bench.flag("enabled", it->enabled);
    it->width = 320;
    for (const auto& [title, rows] :
         std::vector<std::pair<std::string, strings>>{
             {"&File", {"New", "Open…", "Save"}},
             {"&Edit", {"Cut", "Copy", "Paste"}},
             {"&Help", {"About"}}})
    {
        auto entry = it->add_menu(title);
        for (const auto& row : rows)
        {
            entry->add_item(row)->triggered +=
                [&bench, row] { bench.report(row + " triggered"); };
        }
    }
    bench.add_line("auto file = bar->add_menu(\"&File\");\n"
                   "file->add_item(\"New\")->triggered += [] { /* ... */ };");
}

void build_dialog(workbench& bench)
{
    auto it = bench.show<dialog>("dialog", "question");
    bench.text("title", it->title);
    bench.flag("modal", it->modal);
    bench.flag("dim", it->dim);
    bench.event("accepted", it->accepted);
    bench.event("rejected", it->rejected);
    it->title = "Delete the file?";
    it->modal = true;
    it->dim = true;
    it->standard_buttons = dialog::yes | dialog::no;
    it->add<label>()->text = "You cannot undo this.";
    it->anchors.center_in(it->scene()->overlay());
    add_opener(*it, "Open the dialog")->clicked +=
        [it]() mutable { it->open(); };
    bench.add_line(
        "question->standard_buttons = circle::dialog::yes | "
        "circle::dialog::no;\n"
        "question->add<circle::label>()->text = \"You cannot undo "
        "this.\";\n"
        "question->anchors.center_in(question->scene()->overlay());\n"
        "question->open();");
}

void build_drawer(workbench& bench)
{
    auto it = bench.show<drawer>("drawer", "panel");
    bench.choice("edge", it->edge,
                 {{"drawer::left_edge", drawer::left_edge},
                  {"drawer::right_edge", drawer::right_edge},
                  {"drawer::top_edge", drawer::top_edge},
                  {"drawer::bottom_edge", drawer::bottom_edge}});
    bench.number("width", it->width, 60, 600, 10);
    bench.flag("interactive", it->interactive);
    bench.event("closed", it->closed);
    it->width = 260;
    it->height = BIND((it->scene()->height, height), height);
    auto caption = it->add<label>();
    caption->text = "Drag me back to the edge";
    caption->anchors.center_in(caption->parent());
    add_opener(*it, "Open the drawer")->clicked +=
        [it]() mutable { it->open(); };
    bench.add_line("panel->height = BIND_EQ(panel->scene()->height);\n"
                   "panel->open();");
}

void build_tool_tip(workbench& bench)
{
    auto owner = bench.show<button>("button", "save");
    owner->text = "Point at me";
    auto& tip = owner->attached<tool_tip_attached>();
    bench.add_line("auto& tip = save->attached<circle::tool_tip_attached>();");
    bench.edit("tip");
    bench.text("text", tip.text);
    bench.number("delay", tip.delay, 0, 5000);
    bench.number("timeout", tip.timeout, -1, 20000);
    tip.text = "Saves the document";
    tip.delay = 400;
    tip.visible = BIND_EQ(owner->hovered);
    bench.add_line("tip.visible = BIND_EQ(save->hovered);");
}

void build_group_box(workbench& bench)
{
    auto it = bench.show<group_box>("group_box", "network");
    bench.text("title", it->title);
    bench.number("padding", it->padding, 0, 60);
    bench.flag("enabled", it->enabled);
    it->title = "Network";
    auto content = it->add<column>();
    content->spacing = 6;
    content->add<switch_control>()->text = "Wi-Fi";
    content->add<switch_control>()->text = "Bluetooth";
    bench.add_line("auto content = network->add<circle::column>();\n"
                   "content->add<circle::switch_control>()->text = \"Wi-Fi\";");
}

void build_scroll_area(workbench& bench)
{
    auto it = bench.show<scroll_area>("scroll_area", "view");
    bench.number("width", it->width, 50, 600, 10);
    bench.number("height", it->height, 50, 400, 10);
    bench.number("padding", it->padding, 0, 60);
    const std::vector<std::pair<std::string, scroll_bar::policy_t>> policies{
        {"scroll_bar::as_needed", scroll_bar::as_needed},
        {"scroll_bar::always_on", scroll_bar::always_on},
        {"scroll_bar::always_off", scroll_bar::always_off}};
    bench.choice("vertical_scroll_bar_policy", it->vertical_scroll_bar_policy,
                 policies);
    bench.choice("horizontal_scroll_bar_policy",
                 it->horizontal_scroll_bar_policy, policies);
    it->width = 260;
    it->height = 180;
    auto sheet = it->add<rectangle>();
    sheet->width = 500;
    sheet->height = 400;
    sheet->gradient =
        gradient{orientation::vertical, {{0, 0x5b9df5}, {1, 0xa371f7}}};
    it->vertical_scroll_bar_policy = scroll_bar::always_on;
    bench.add_line("auto sheet = view->add<circle::rectangle>();\n"
                   "sheet->width = 500;\n"
                   "sheet->height = 400;");
}

void build_label(workbench& bench)
{
    auto it = bench.show<label>("label", "title");
    bench.text("text", it->text);
    bench.number("width", it->width, 10, 600, 10);
    bench.number("font.pixel_size", it->font.pixel_size, 6, 96);
    bench.choice("font.weight", it->font.weight,
                 {{"font_weight::light", font_weight::light},
                  {"font_weight::normal", font_weight::normal},
                  {"font_weight::bold", font_weight::bold}});
    bench.flag("font.italic", it->font.italic);
    bench.flag("font.underline", it->font.underline);
    bench.choice("wrap_mode", it->wrap_mode,
                 {{"text::no_wrap", text::no_wrap},
                  {"text::word_wrap", text::word_wrap},
                  {"text::wrap_anywhere", text::wrap_anywhere}});
    bench.choice("elide", it->elide,
                 {{"text::elide_none", text::elide_none},
                  {"text::elide_left", text::elide_left},
                  {"text::elide_middle", text::elide_middle},
                  {"text::elide_right", text::elide_right}});
    it->text = "The quick brown fox jumps over the lazy dog";
    it->font.pixel_size = 24;
    it->width = 340;
    it->wrap_mode = text::word_wrap;
}

void build_rectangle(workbench& bench)
{
    auto it = bench.show<rectangle>("rectangle", "card");
    bench.number("width", it->width, 0, 400, 10);
    bench.number("height", it->height, 0, 300, 10);
    bench.number("radius", it->radius, 0, 200);
    bench.number("border_width", it->border_width, 0, 40);
    bench.number("rotation", it->rotation, -360, 360, 5);
    bench.number("scale", it->scale, 0.1, 3, 0.1);
    bench.number("opacity", it->opacity, 0, 1, 0.1);
    it->gradient =
        gradient{orientation::vertical, {{0, 0x5b9df5}, {1, 0xa371f7}}};
    it->border_color = color{0x1b2230};
    bench.add_line("card->gradient = circle::gradient{\n"
                   "    circle::orientation::vertical, {{0, 0x5b9df5}, {1, "
                   "0xa371f7}}};\n"
                   "card->border_color = circle::color{0x1b2230};");
    it->width = 200;
    it->height = 130;
    it->radius = 16;
}

void build_canvas(workbench& bench)
{
    auto it = bench.show<canvas>("canvas", "flower");
    bench.number("width", it->width, 20, 400, 10);
    bench.number("height", it->height, 20, 300, 10);
    bench.number("rotation", it->rotation, -360, 360, 5);
    bench.flag("antialiasing", it->antialiasing);
    it->width = it->height = 200;
    it->paint += [self = it.get()](context_2d& paint) {
        const float half = std::min(*self->width, *self->height) / 2;
        paint.translate(*self->width / 2, *self->height / 2);
        paint.global_alpha = 0.6f;
        for (int petal = 0; petal < 8; ++petal)
        {
            paint.rotate(std::numbers::pi_v<float> / 4);
            paint.fill_style = petal % 2 ? color{0x5b9df5} : color{0xe5534b};
            paint.begin_path();
            paint.move_to(0, 0);
            paint.bezier_curve_to(half * 0.6f, -half * 0.6f, half, -half * 0.3f,
                                  half, 0);
            paint.bezier_curve_to(half, half * 0.3f, half * 0.6f, half * 0.6f,
                                  0, 0);
            paint.fill();
        }
    };
    bench.add_line("flower->paint += [](circle::context_2d& paint) {\n"
                   "    paint.fill_style = circle::color{0x5b9df5};\n"
                   "    paint.begin_path();\n"
                   "    paint.move_to(100, 100);\n"
                   "    paint.bezier_curve_to(160, 40, 200, 70, 200, 100);\n"
                   "    paint.bezier_curve_to(200, 130, 160, 160, 100, 100);\n"
                   "    paint.fill();\n"
                   "};");
}

} // namespace

const std::vector<gallery_page>& gallery_pages()
{
    static const std::vector<gallery_page> pages{
        {"Buttons", "button", "Runs an action, or stays down when checkable.",
         "click push toggle", build_button},
        {"Buttons", "check_box", "Turns an option on or off.",
         "tick tristate option", build_check_box},
        {"Buttons", "radio_button", "Chooses one of several options.",
         "exclusive option group", build_radio_button},
        {"Buttons", "switch_control", "A switch that can also be dragged.",
         "toggle on off", build_switch},
        {"Buttons", "tool_button", "A compact button for a tool_bar.",
         "toolbar icon", build_tool_button},
        {"Values", "busy_indicator", "Shows that something is going on.",
         "spinner loading wait", build_busy_indicator},
        {"Values", "dial", "A round slider.", "knob rotate", build_dial},
        {"Values", "double_spin_box", "Edits a number with decimals.",
         "float number stepper", build_double_spin_box},
        {"Values", "progress_bar", "Shows how much of a task is done.",
         "loading", build_progress_bar},
        {"Values", "slider", "Chooses a value from a range.", "range volume",
         build_slider},
        {"Values", "spin_box", "Edits a whole number.", "integer stepper",
         build_spin_box},
        {"Text", "label", "Shows text in the font and color of the theme.",
         "text font elide wrap", build_label},
        {"Text", "password_field", "A text_field that hides what is typed.",
         "secret login", build_password_field},
        {"Text", "text_area", "Edits several lines.", "multiline editor",
         build_text_area},
        {"Text", "text_field", "Edits one line.", "input entry mask",
         build_text_field},
        {"Lists and tables", "combo_box", "Chooses a row from a list.",
         "select dropdown", build_combo_box},
        {"Lists and tables", "grid_view",
         "Shows the rows of a model as tiles. Only those in view exist.",
         "tiles model", build_grid_view},
        {"Lists and tables", "list_view",
         "Shows the rows of a model. Only those in view exist.",
         "model delegate", build_list_view},
        {"Lists and tables", "table_view",
         "Shows, selects and edits cells. Double-click a cell.",
         "spreadsheet grid model", build_table_view},
        {"Lists and tables", "tree_view",
         "A table whose rows expand and collapse.", "hierarchy files nodes",
         build_tree_view},
        {"Navigation", "drawer", "A panel that slides in from an edge.",
         "side panel", build_drawer},
        {"Navigation", "menu", "A list of commands with submenus.",
         "context popup", build_menu},
        {"Navigation", "menu_bar", "The menus of a window.", "file edit",
         build_menu_bar},
        {"Navigation", "tab_bar", "Switches between pages.", "tabs",
         build_tab_bar},
        {"Popups", "dialog", "Asks for an answer.", "modal question",
         build_dialog},
        {"Popups", "tool_tip", "Explains the control under the pointer.",
         "hint hover", build_tool_tip},
        {"Containers", "group_box", "A titled frame around controls.",
         "panel frame", build_group_box},
        {"Containers", "scroll_area", "Scrolls content that does not fit.",
         "scrollbar view", build_scroll_area},
        {"Drawing", "canvas", "Draws paths, text and gradients of your own.",
         "paint bezier context_2d", build_canvas},
        {"Drawing", "rectangle", "A filled, rounded and bordered area.",
         "gradient radius border shape", build_rectangle}};
    return pages;
}
