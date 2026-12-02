# Circle demo

The player dashboard remains the default screen. Select **Open API showcase**
at the bottom, or start directly in the showcase:

```sh
build/debug/examples/demo/circle-demo --showcase
```

The five tabs cover the native APIs and their interaction contracts:

| Tab | Interactive examples |
| --- | --- |
| Text / Image | Text alignment, exact-size Fit, styles, capitalization with apostrophes; all seven Image fill modes, alignment, clipping and painted size; GridLayout spans, size hints, fill/uniform sizing and moving a derived COMPONENT with inherited DECLARE between layouts |
| Gestures / Animation | MouseArea click/double-click/hold/release/cancel, acceptance controls, local coordinates and wheel events; Button release/hold/cancel, flat/highlighted; delayed attached ToolTip on an owner animated by Behavior; SequentialAnimation with nested ParallelAnimation, string PropertyAction, numeric opacity/scale animation and zero-loop playback |
| Popup / Dialog | Modal/dim settings, every outside/escape close-policy flag, enabled/disabled enter/exit transitions, opacity binding with Behavior, repeated close notifications; standard Dialog buttons, replaceable externally owned header/content/footer and standalone DialogButtonBox role signals |
| List / Loader | Add/displaced transitions, insertion/removal, live cell and viewport sizes, bound delegate opacity/scale across recycling and attached ScrollIndicator; active/asynchronous Loader, inherited declarative components and replacing the native factory |
| Effects / Window | ConicalGradient angle/stops, local SkSL ShaderEffect with reactive uniform and item sampler, DropShadow, inverted/non-inverted OpacityMask; borderless windows and native title-strip dragging |

For gesture comparison, reject double-click or press-and-hold and watch the click
counter. The cancel-during-press toggle exercises cancellation from inside the
press callback. Hover the animated Button to check that its ToolTip delay and
timeout are not restarted by visual updates.

For binding preservation, change popup/delegate opacity, close and reopen the
popup, insert list rows, then scroll away and back. Disable transitions to compare
the synchronous completion path. Switch to custom Dialog parts to exercise their
external ownership; the standard parts are retained and restored when unchecked.

States are represented by ordinary bindings, not a state interpreter. Translation
catalog support remains planned, and Qt `.qsb`/render-thread Animators are not
claimed by these native examples.

In borderless mode, drag the title strip above the tabs. The SDL hit-test handles
Wayland's input serial; where unsupported, the strip tries `start_system_move()`.
The bottom **Restore window borders** and **Quit** buttons stay available.
Browsers and dummy video drivers can report unsupported native window operations.

The Image sample is a procedurally generated BMP in a unique temporary directory,
removed on normal native shutdown; browsers use their virtual filesystem.
The SkSL asset is copied into the native build and
preloaded into the WebAssembly filesystem; neither depends on the working directory.

## Automated checks and snapshots

```sh
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy \
  build/debug/examples/demo/circle-demo --smoke-test

CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy \
  build/debug/examples/demo/circle-demo --tab 4 --snapshot /tmp/circle-demo.png
```

Tab numbers are zero-based. `--smoke-test` renders all tabs, sends pointer events,
checks accepted hold/double-click behavior, completes grouped and zero-loop
animations, closes a popup twice, replaces Dialog parts, recycles list delegates,
reloads the Loader and verifies Image decoding and SkSL compilation. It exits
without opening the event loop. Native CTest registers this as `circle-demo-smoke`
when examples and tests are enabled. OpenGL can be checked with the same flag and
a real SDL display driver.

For WebAssembly, serve the build's `examples` directory and open
`demo/circle-demo.html`; the `.data` file next to the HTML contains the shader.
