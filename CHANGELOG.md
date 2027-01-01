# Changelog

Versions follow the rules in [Versions and compatibility](docs/versioning.md).

## Unreleased: first beta

The first public version of Circle: reactive properties and bindings, items,
anchors and layouts, about forty controls with light and dark themes, text editing
with bidirectional text, models and views, animations, effects, and windows on Linux,
Windows and macOS, in browsers and inside another framework's window. The
[QML guide](docs/qml-guide.md) lists what each type covers and what is missing.

### Known limits

- Desktop screen readers are not connected; only the browser build exposes the
  accessibility tree.
- Android builds in CI but has not been tested on devices.
- `text` shows plain text only. Editors have no rich text either. The experimental
  `markdown_view` shows formatted documents, but without images.
- A page in a browser holds one Circle window.

### Changes for code written before the beta

These notes help if you built an application on the development branch. Skip them if
you are new to Circle.

- Slider defaults to `no_snap`. Set `snap_mode = slider::snap_always` to retain
  stepped dragging when `step_size` is positive.
- Replace `combo_box::count()` and `menu::count()` with the read-only `count`
  property. Use `*control.count` for an integer snapshot or `BIND_EQ(control.count)`
  for a live value. Repeater count and Item child extents are also read-only.
  Item `z` now uses `unit`, including in explicitly typed callbacks.
- Alignments are `circle::horizontal_alignment` and `circle::vertical_alignment`, the
  same for Text, Image, the text editors and layout hints. Write `align_right` instead
  of `text::align_right`, and replace hard-coded or stored numbers.
- Directions are `circle::orientation` everywhere. Replace `slider::vertical`,
  `list_view_base::horizontal`, `scroll_indicator::orientation_t::vertical` and the like
  by `orientation::vertical` or `orientation::horizontal`.
- A `gradient` is vertical by default and paints as soon as it has stops.
  `gradient::none` is gone; assign `gradient{}` to remove one.
- `spin_box` and `double_spin_box` have small arrows at the right edge instead of a button
  on each side. Their text is aligned to the left and they are 120 wide by default, not 180.
- `table_view` and `tree_view` have the accessible roles `table` and `tree` instead of
  `list`, with rows and cells inside. A delegate that set a cell role itself can drop it.
- Fonts added with `font_database::add_memory()` or `add_file()` are found by their name
  also when it has capital letters. `set_emergency_family()` names the added font for
  families that do not exist and for text without a family; it no longer replaces fonts
  that the system has.
- `gfx::context` has only `canvas`, `opacity` and `device_pixel_ratio` left. Its SDL
  members, `surface`, `device` and `runtime_service` were internal; use the runtime of
  the scene where you need one.
- `font_database::set_emergency_familly()` is now `set_emergency_family()`.
- `reset_horizontal_alignment()` of Text and the text editors is gone, and an
  assigned `align_left` no longer keeps right-to-left text at the left. Set
  `align_by_text_direction = false` for that.
- `menu` is as wide as the theme's `menu_width` (200) instead of its widest item,
  and longer labels end with an ellipsis. Set `width` on a menu or `menu_width` in
  the theme for another width.
  `padding` now also insets its items.
- Single-line labels of controls, GroupBox and Dialog titles and placeholders end
  with an ellipsis when too long instead of running past the control. `text`
  itself only does so with `elide` set.
- `behavior` is now `behavior<T>`: write `behavior<unit>` where you name the type.
  Calls of `behavior_on()` do not change, but need `circle/behavior.hpp`.
  `color_animation` is an alias of `property_animation<color>`.
- Font weights moved to `font_weight` and have the values of Qt: `light` is 300,
  `black` is 900, `bold_` became `font_weight::bold`. `book` and `fat` are gone.
- Buttons emit `toggled` before `released`, as in Qt.
- `group_box` keeps clicks from the items below it and is a focus scope, like the new
  `pane` and `frame`. Its title stays inside `left_padding` and `right_padding`.
- `scroll_area` and `tool_bar` are panes too, with `padding`. They are focus scopes now:
  where an editor inside set `focus = true`, call `force_active_focus()`.
- A `list_model` of your own has to emit `rows_moved` when it moves rows.
- `vector_model` rows can no longer be changed through `operator[]`, which did not tell
  the views. Use `set(index, value)` or `update(index, change)`.
- `item::cursor` strings are replaced by `cursor_shape` with the values of
  `Qt::CursorShape`, for example `cursor_shape::pointing_hand_cursor`. Hosts get the
  shape in `platform_services::set_cursor`.
- `platform_services` replaces `embedded_platform_services` and the virtual functions of
  `scene` such as `set_cursor()` and `clipboard_text()`. Instead of overriding them,
  pass functions to `set_platform_services()` of the scene, window or embedded view.
  `start_text_input`, which gets the input hints, and `stop_text_input` replace
  `set_text_input_active`, and `set_text_input_area` replaces `set_input_method_area`.
- Old aliases are gone: use `text` instead of the `value` of Text, `map_to_scene()`
  instead of `map_to_window()`, `window_flags::frameless_window_hint` instead of the
  `bool` of the Window constructor and `borderless()`, and
  `runtime::request_continuous_frames()` instead of the `application` pair.
- `align_baseline` now lines up the text baselines of a row instead of centering the
  items. `item::baseline_offset` and baseline anchors are new.
- Closing one of several windows now closes it, and the application quits after the
  last one. `window::closing` can reject that. `application::quit()` asks the open
  windows too.
- Keys of the numeric keypad arrive as digits, operators or navigation keys instead
  of unnamed codes, except for `key_code::keypad_enter`.
- `list_view` rows take the size of their delegates. `cell_size` is 0 by default instead
  of 40; set it to give all rows one size. Inserting or removing rows before the
  visible ones no longer moves these.
- Changing the theme of one item needs no scene of its own: use
  `item::adjust_theme()`. `resolved_theme()` is public and belongs to `item`.
- `menu::item_at()` returns any row as an `item_ptr`. Use `menu_item_at()` where you
  need the `menu_item`.
- Children added to `scroll_area`, `group_box`, `tool_bar`, a `container` such as
  `tab_bar`, `menu` and `menu_bar` belong to the content, also with `CHILD`. Replace
  `scroll_area::add_content<T>()` with `add<T>()`. `content_item()->add<T>()` still
  works. Children you placed directly in such a control, to cover it, become siblings.
  This holds for an `item_ptr` or `popup` pointer to the control too. Your own type
  redirects children by overriding `item::child_host()` instead of hiding `add()`, and
  a type that hid `insert()` or `insert_after()` now overrides them.
- `item::visible` reads false below a hidden ancestor, also for the content of a
  closed popup. A child's `value_changed()` then reports the ancestor's changes
  too. `child_visibility_changed` still reports only children hidden or shown
  themselves.
- `item::enabled` reads false below a disabled ancestor. Keep the value elsewhere
  if you need the one assigned to the item. Dimming both a group and its child by
  `enabled` now applies twice. Custom controls use `enabled` instead of
  `effectively_enabled()` and `enabled.value_changed()` instead of
  `on_effective_enabled_changed()`.
- `flickable` and `list_view` no longer clip by default. Set `clip = true` where
  content must stay inside; `scroll_area` still clips its content.
- `list_view` no longer replaces a `current_index` of -1 or past the end, and
  `model->reset()` keeps the index. A model filled with `reset()` instead of
  insertions starts without a current row, so assign `current_index = 0`.
- Popup, Dialog, Menu, Drawer and ToolTip are no longer items:
  - They stay with their parent, so `x` and `y` are relative to it. Use
    `open_at()` for scene coordinates.
  - They are not in `children()` and do not convert to `item_ptr`. Use
    `set_parent()` instead of `parent->add(popup)`, and `child_host()` where a
    function takes the parent item.
  - Children belong to `content_item`, inset by `padding`. Set `padding = 0` to
    keep the old positions.
  - `anchors` only has `center_in()`.
  - A plain Popup stays inside the window only with `margins = 0`.
  - `focus` replaces `take_focus` and is false for a plain Popup, which then
    ignores Escape.
- Replace Popup dismissal booleans with close_policy.
- `tab_bar::count()` is now the read-only `count` property inherited from
  `container`; `add_tab()` still returns an owned `tab_button`.
- Replace `radio_button::group` strings with sibling `auto_exclusive` (the
  RadioButton default) or an explicit `button_group`.
- Observe `active_focus`, not `focus`, for "receives keys" state; `focus` is now
  a scoped request. Use `focus_policy` instead of relying on every control
  taking click focus. Timer `running` now starts/stops it; use `restart()`
  where start() previously restarted a running timer.
- Replace Dialog accept/reject text/visibility helpers and finished/no_result
  with standard buttons and integer result codes. Retain external owners for
  custom Dialog parts.
- Keep transition owners alive while assigned to Popup/ListView tracking references.
- Shader files use native SkSL, not Qt .qsb packages. Loader asynchronous creation
  is deferred owner-thread polish, not background incubation or QML loading.
- On macOS `key_modifiers::control` is the Command key and `meta` the Control key, as in Qt,
  also in browsers. Remove shortcuts such as `"Meta+S"` that were there for macOS.
- Circle no longer writes the name of the renderer to the console. Use
  `window::renderer_name()`.
