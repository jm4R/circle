---
name: circle-controls-theme
description: Reference for Circle's GUI controls (control/abstract_button/button/tool_button/check_box/radio_button/switch_control/text_field/password_field/text_area/slider/progress_bar/spin_box/combo_box/menu/tool_tip/dialog/drawer/tab_bar/tool_bar/tool_separator/menu_bar/group_box/separator), the window theme system (window::theme, light_theme/dark_theme), the overlay/popup mechanism, and the project's QML-Quick-Controls API-compatibility rules. Use this skill whenever you add or modify a GUI control, touch window theming, work with popup/overlay/modal behavior, or need to decide whether a new control member's name/type/default/signal should match Qt Quick Controls conventions.
---

# Circle controls and themes

Use the project documentation as the source of truth. Read the linked sections
relevant to the task before changing this subsystem; do not duplicate their
architecture or API descriptions in this skill.

- [Public controls, themes and overlays](../../../docs/user-guide.md#controls-themes-and-overlays).
- [Control composition and theme internals](../../../docs/architecture.md#themes-and-composed-controls).
- [Qt Quick naming and signal compatibility rules](../../../docs/qml-guide.md#api-compatibility-rules).
- [Unresolved API foundations](../../../docs/roadmap.md#foundations-and-unresolved-decisions).

- [Public export annotations, ABI allowlist and internal-test linkage](../../../docs/architecture.md#shared-library-exports).

- [Read-only state, private writers and notification/binding contracts](../../../docs/user-guide.md#read-only-observable-state).

- [Focus policy, tab stops and active-focus visuals](../../../docs/user-guide.md#keyboard-focus);
  scope/traversal internals in [scene association and focus](../../../docs/architecture.md#scene-association-and-focus).
