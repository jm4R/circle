#pragma once

#include <circle/accessibility.hpp>

#include <string>
#include <vector>

namespace circle::detail {

// Mirrors a window's semantic tree into a visually hidden ARIA DOM subtree
// next to the canvas, so browser accessibility APIs and screen readers can
// read it. Activation and focus requests from the DOM become scene actions.
class web_accessibility final : public accessibility_adapter
{
public:
    explicit web_accessibility(scene& owner);
    ~web_accessibility() override;

    void tree_changed(scene& owner) override;
    void focus_changed(scene& owner, item* focused) override;

    void perform(int node, int action);
    int focused_node() const { return focused_node_; }
    const std::string& published() const { return published_; }

private:
    int serialize(const accessible_node& node, std::string& output);

    scene& owner_;
    int handle_{-1};
    std::string published_;
    struct source
    {
        item_ptr target;
        int part{-1};
    };
    std::vector<source> nodes_;
    // The innermost node with focus, which can be a cell of the focused table.
    int focused_node_{-1};
};

// The ARIA role used for a Circle role; empty for plain text containers.
const char* aria_role(accessible_role role);
// The same for a node, whose states can ask for another role.
const char* aria_role(const accessible_description& node);

} // namespace circle::detail
