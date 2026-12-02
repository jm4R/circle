#include "private/web_accessibility.hpp"

#include <circle/scene.hpp>

#include <cstdint>
#include <cstdio>

#ifdef __EMSCRIPTEN__
#    include <emscripten/em_js.h>
#    include <emscripten/em_macros.h>
#endif

namespace circle::detail {

const char* aria_role(accessible_role role)
{
    switch (role)
    {
    case accessible_role::button:
        return "button";
    case accessible_role::check_box:
        return "checkbox";
    case accessible_role::radio_button:
        return "radio";
    case accessible_role::slider:
        return "slider";
    case accessible_role::spin_box:
        return "spinbutton";
    case accessible_role::combo_box:
        return "combobox";
    case accessible_role::editable_text:
        return "textbox";
    case accessible_role::page_tab:
        return "tab";
    case accessible_role::page_tab_list:
        return "tablist";
    case accessible_role::tool_bar:
        return "toolbar";
    case accessible_role::menu_bar:
        return "menubar";
    case accessible_role::menu_item:
        return "menuitem";
    case accessible_role::popup_menu:
        return "menu";
    case accessible_role::dialog:
        return "dialog";
    case accessible_role::progress_bar:
        return "progressbar";
    case accessible_role::scroll_bar:
        return "scrollbar";
    case accessible_role::list:
        return "list";
    case accessible_role::list_item:
        return "listitem";
    case accessible_role::grouping:
        return "group";
    case accessible_role::separator:
        return "separator";
    case accessible_role::tool_tip:
        return "tooltip";
    case accessible_role::pane:
        return "region";
    case accessible_role::graphic:
        return "img";
    case accessible_role::alert:
        return "alert";
    case accessible_role::static_text:
    case accessible_role::no_role:
        break;
    }
    return "";
}

namespace {

void append_json_string(std::string& output, const std::string& value)
{
    output.push_back('"');
    for (const char raw : value)
    {
        const auto symbol = static_cast<unsigned char>(raw);
        switch (symbol)
        {
        case '"':
            output += "\\\"";
            break;
        case '\\':
            output += "\\\\";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            if (symbol < 0x20)
            {
                char escaped[8];
                std::snprintf(escaped, sizeof escaped, "\\u%04x", symbol);
                output += escaped;
            }
            else
            {
                output.push_back(raw);
            }
        }
    }
    output.push_back('"');
}

void append_number(std::string& output, float value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.2f", value);
    output += buffer;
}

} // namespace

int web_accessibility::serialize(const accessible_node& node,
                                 std::string& output)
{
    const int id = static_cast<int>(nodes_.size());
    nodes_.push_back(node.source);
    output += "{\"id\":";
    output += std::to_string(id);
    output += ",\"role\":";
    append_json_string(output, aria_role(node.role));
    output += ",\"name\":";
    append_json_string(output, node.name);
    output += ",\"description\":";
    append_json_string(output, node.description);
    output += ",\"value\":";
    append_json_string(output, node.value);
    output += ",\"states\":";
    output += std::to_string(static_cast<std::uint32_t>(node.states));
    output += ",\"actions\":";
    output += std::to_string(static_cast<std::uint32_t>(node.actions));
    output += ",\"x\":";
    append_number(output, node.bounds.x);
    output += ",\"y\":";
    append_number(output, node.bounds.y);
    output += ",\"width\":";
    append_number(output, node.bounds.width);
    output += ",\"height\":";
    append_number(output, node.bounds.height);
    output += ",\"children\":[";
    bool first = true;
    for (const auto& child : node.children)
    {
        if (!first)
        {
            output.push_back(',');
        }
        first = false;
        serialize(child, output);
    }
    output += "]}";
    return id;
}

} // namespace circle::detail

#ifdef __EMSCRIPTEN__

extern "C" {

EMSCRIPTEN_KEEPALIVE void
    circle_web_accessibility_perform(circle::detail::web_accessibility* target,
                                     int node, int action)
{
    target->perform(node, action);
}
}

EM_JS_DEPS(circle_web_accessibility, "$UTF8ToString");

EM_JS(int, circle_a11y_create, (void* adapter), {
    var registry = Module.circleAccessibility ||
                   (Module.circleAccessibility = {next : 0, trees : {}});
    var handle = ++registry.next;
    var container = document.createElement("div");
    container.id = "circle-a11y-" + handle;
    container.setAttribute("role", "application");
    container.style.cssText =
        "position:absolute;overflow:hidden;opacity:0;pointer-events:none;" +
        "left:0;top:0;width:0;height:0";
    var canvas = Module.canvas;
    (canvas && canvas.parentNode ? canvas.parentNode : document.body)
        .appendChild(container);
    if (canvas)
    {
        canvas.setAttribute("aria-owns", container.id);
    }
    registry.trees[handle] = {adapter : adapter, container : container};
    return handle;
});

EM_JS(void, circle_a11y_update, (int handle, const char* json), {
    var tree = Module.circleAccessibility.trees[handle];
    if (!tree)
    {
        return;
    }
    var container = tree.container;
    var canvas = Module.canvas;
    if (canvas)
    {
        container.style.left = canvas.offsetLeft + "px";
        container.style.top = canvas.offsetTop + "px";
        container.style.width = canvas.clientWidth + "px";
        container.style.height = canvas.clientHeight + "px";
    }
    var data = JSON.parse(UTF8ToString(json));
    var states = {
        focusable : 1, focused : 2, checkable : 4, checked : 8, mixed : 16,
        pressed : 32, disabled : 64, editable : 128, readOnly : 256,
        multiLine : 512, password : 1024, selected : 2048, expanded : 4096,
        modal : 8192
    };
    var actions = {press : 1, toggle : 2, increase : 4, decrease : 8,
                   focus : 16};
    var perform = function(id, action)
    {
        _circle_web_accessibility_perform(tree.adapter, id, action);
    };
    var build = function(node, parentLeft, parentTop)
    {
        var element = document.createElement("div");
        element.id = container.id + "-" + node.id;
        element.style.cssText = "position:absolute;left:" +
                                (node.x - parentLeft) + "px;top:" +
                                (node.y - parentTop) + "px;width:" +
                                node.width + "px;height:" + node.height + "px";
        if (node.role)
        {
            element.setAttribute("role", node.role);
        }
        if (node.name)
        {
            if (node.role)
            {
                element.setAttribute("aria-label", node.name);
            }
            else
            {
                element.textContent = node.name;
            }
        }
        if (node.description)
        {
            element.setAttribute("aria-description", node.description);
        }
        var numeric = node.role == "slider" || node.role == "spinbutton" ||
                      node.role == "progressbar" || node.role == "scrollbar";
        if (node.value)
        {
            if (numeric && !isNaN(parseFloat(node.value)))
            {
                element.setAttribute("aria-valuenow", node.value);
            }
            else if (node.role == "textbox" || node.role == "combobox")
            {
                element.setAttribute("aria-valuetext", node.value);
                if (!(node.states & states.password))
                {
                    element.textContent = node.value;
                }
            }
        }
        if (node.states & states.checkable)
        {
            element.setAttribute("aria-checked",
                                 node.states & states.mixed     ? "mixed"
                                 : node.states & states.checked ? "true"
                                                                : "false");
        }
        else if (node.states & states.mixed)
        {
            element.setAttribute("aria-checked", "mixed");
        }
        if (node.states & states.disabled)
        {
            element.setAttribute("aria-disabled", "true");
        }
        if (node.states & states.selected)
        {
            element.setAttribute("aria-selected", "true");
        }
        if (node.states & states.expanded)
        {
            element.setAttribute("aria-expanded", "true");
        }
        if (node.states & states.readOnly)
        {
            element.setAttribute("aria-readonly", "true");
        }
        if (node.states & states.multiLine)
        {
            element.setAttribute("aria-multiline", "true");
        }
        if (node.states & states.modal)
        {
            element.setAttribute("aria-modal", "true");
        }
        if (node.states & states.focusable)
        {
            element.tabIndex = -1;
        }
        if (node.actions & (actions.press | actions.toggle))
        {
            element.addEventListener("click", function(event) {
                event.preventDefault();
                perform(node.id, node.actions & actions.press ? actions.press
                                                              : actions.toggle);
            });
        }
        if (node.actions & actions.focus)
        {
            element.addEventListener("focus",
                                     function() { perform(node.id, actions.focus); });
        }
        for (var i = 0; i < node.children.length; ++i)
        {
            element.appendChild(build(node.children[i], node.x, node.y));
        }
        return element;
    };
    container.replaceChildren(build(data, 0, 0));
});

EM_JS(void, circle_a11y_focus, (int handle, int node), {
    var tree = Module.circleAccessibility.trees[handle];
    var canvas = Module.canvas;
    if (!tree || !canvas)
    {
        return;
    }
    if (node < 0)
    {
        canvas.removeAttribute("aria-activedescendant");
    }
    else
    {
        canvas.setAttribute("aria-activedescendant",
                            tree.container.id + "-" + node);
    }
});

EM_JS(void, circle_a11y_destroy, (int handle), {
    var tree = Module.circleAccessibility.trees[handle];
    if (!tree)
    {
        return;
    }
    tree.container.remove();
    delete Module.circleAccessibility.trees[handle];
    var canvas = Module.canvas;
    if (canvas && canvas.getAttribute("aria-owns") == tree.container.id)
    {
        canvas.removeAttribute("aria-owns");
        canvas.removeAttribute("aria-activedescendant");
    }
});

#endif

namespace circle::detail {

web_accessibility::web_accessibility(scene& owner) : owner_{owner}
{
#ifdef __EMSCRIPTEN__
    handle_ = circle_a11y_create(this);
#endif
}

web_accessibility::~web_accessibility()
{
#ifdef __EMSCRIPTEN__
    circle_a11y_destroy(handle_);
#endif
}

void web_accessibility::tree_changed(scene& owner)
{
    nodes_.clear();
    std::string json;
    serialize(owner.accessibility_tree(), json);
    if (json == published_)
    {
        return;
    }
    published_ = std::move(json);
#ifdef __EMSCRIPTEN__
    circle_a11y_update(handle_, published_.c_str());
#endif
    focus_changed(owner, owner.active_focus_item().get());
}

void web_accessibility::focus_changed(scene&, item* focused)
{
    int node = -1;
    for (std::size_t i = 0; focused && i < nodes_.size(); ++i)
    {
        if (nodes_[i].get() == focused)
        {
            node = static_cast<int>(i);
            break;
        }
    }
#ifdef __EMSCRIPTEN__
    circle_a11y_focus(handle_, node);
#else
    static_cast<void>(node);
#endif
}

void web_accessibility::perform(int node, int action)
{
    if (node < 0 || node >= static_cast<int>(nodes_.size()) || !nodes_[node])
    {
        return;
    }
    owner_.perform_accessibility_action(*nodes_[node],
                                        static_cast<accessible_action>(action));
}

} // namespace circle::detail
