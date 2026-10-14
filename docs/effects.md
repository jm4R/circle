# Layers and MultiEffect

Circle follows the Qt Quick split between `Item.layer`, `ShaderEffectSource`,
and `QtQuick.Effects.MultiEffect`. A shadow on arbitrary content belongs to
`multi_effect`, not to invented `rectangle::shadow_*` properties.
`rectangular_shadow` remains the cheaper source-free rounded-rectangle path.

## Public API

### Item layer

Every item has `layer.enabled`, `layer.live`, `layer.smooth`,
`layer.source_rect`, `layer.texture_size`, and `layer.effect`.

Enabling a layer captures the item's local content and descendants into a
transparent texture. The root's position, rotation, scale, opacity, and
visibility are presentation state, outside that capture. Children retain
their own transforms, clipping, visibility, opacity, and nested layers.
The root's opacity is applied once when the completed layer is composed.
This deliberately differs from non-layered overlapping children.

`source_rect == rect{}` selects the item's width and height. Coordinates are
local logical units; an expanded rectangle captures overflow unless the item
clips it. `texture_size` specifies physical pixels; zero components use the
logical capture size times `gfx::context::device_pixel_ratio`.

Unchanged content reuses its immutable snapshot. `live = false` freezes
content updates after the first capture; `schedule_update()` requests another
capture. Changes to source, capture bounds, resolution, or DPR require a new
snapshot even when frozen. Disabling the layer releases its capture.

### Explicit source

`shader_effect_source` is both a visual item and a texture provider. It exposes
`source_item`, `source_rect`, `texture_size`, `live`, `smooth`, `hide_source`,
`recursive`, `schedule_update()`, and `scheduled_update_completed`.

Use it when a separately controlled snapshot is needed. It uses the same
internal `detail::source_layer` capture implementation as `item.layer`, but
owns a separate capture instance. The returned `gfx::texture` contains a
shared immutable backend storage and its logical bounds, not a mutable layer
object. The public texture API does not expose Skia.

`hide_source` reference-counts suppression of the source's ordinary rendering
without disabling hit-testing. It is restored when the reference is removed
or the source object is destroyed. Capturing an `opacity = 0` or invisible
root also works; invisible sources themselves do not receive input.
The capture does not forward input from its displayed copy.

With `recursive = true`, a recursive read of the same capture samples the
previous completed snapshot. The first feedback image is transparent.
Frozen feedback advances with `schedule_update()`. Live recursive sources use
a 16 ms application timer, stopped on source destruction or when live/recursive
is disabled. Ordinary dependency cycles produce transparent input rather than
unbounded recursion; use explicit recursive sources for feedback.

### Glow

`glow` corresponds to `Qt5Compat.GraphicalEffects.Glow`. It captures arbitrary source alpha, blurs and colorizes it, and composites the original source above the result. Its properties are `source`, `color`, `radius`, `spread`, `transparent_border`, and the compatibility property `cached`.

```cpp
#include <circle/glow.hpp>

auto halo = root->add<glow>();
halo->source = label;
halo->anchors.fill(label);
halo->radius = 12;
halo->spread = .4f;
halo->color = color{40, 220, 190, 210};
```

`transparent_border` controls whether the result and source capture are padded by `radius`. `samples` is intentionally absent: Skia chooses the blur kernel for raster and Ganesh backends. Circle already caches immutable input and output textures, so `cached` does not allocate an additional compatibility cache.

### RectangularGlow

`rectangular_glow` corresponds to Qt5Compat `RectangularGlow` and is the cheaper choice for rectangular content. It has no `source`; place it below the rectangle and bind its geometry. `corner_radius` is initially bound to `glow_radius`, matching Qt's default binding. Assigning `corner_radius` replaces that binding.

```cpp
#include <circle/rectangular_glow.hpp>

auto halo = root->add<rectangular_glow>();
halo->anchors.fill(panel);
halo->glow_radius = 16;
halo->spread = .25f;
halo->corner_radius =
    BIND((panel->radius, r), (halo->glow_radius, g), r + g);
halo->color = color{70, 170, 255, 190};
```

The glow may render outside its item but does not expand parent layout geometry or participate in hit-testing. `cached` is a compatibility placeholder because the component draws directly and Ganesh retains GPU resources.

### RadialGradient

`radial_gradient` corresponds to `Qt5Compat.GraphicalEffects.RadialGradient`. It fills its item with an elliptical gradient and provides `gradient`, `horizontal_offset`, `vertical_offset`, `horizontal_radius`, `vertical_radius`, `angle`, `source`, and the compatibility property `cached`.

```cpp
#include <circle/radial_gradient.hpp>

auto spot = root->add<radial_gradient>();
spot->width = spot->height = 200;
spot->horizontal_radius = spot->vertical_radius = 100;
spot->gradient = gradient{gradient::vertical, {
    gradient_stop{0.f, 0xffd166},
    gradient_stop{1.f, argb(0x00ffd166)},
}};
```

The geometry follows Qt's shader: the center is the item center moved by the offsets, and stop `1.0` lies `horizontal_radius` / `vertical_radius` pixels from it. The radii are initially bound to `width` and `height`, so by default the item edge is at position `0.5`; assigning a radius replaces that binding, and a non-positive radius makes everything except the center line take the last stop. `angle` rotates the ellipse clockwise in degrees. As in Qt, the rotation happens in coordinates normalized by the item size, so a rotated ellipse is skewed in a non-square item. Only the stops of `gradient` are used; its orientation is ignored. The default gradient goes from white to black.

When `source` is set, the gradient is multiplied by the source alpha stretched to the effect item, exactly like Qt's mask variant; the source is not drawn and is not hidden automatically. A null or destroyed `source` paints the whole item. The gradient is drawn directly as a Skia shader, so `cached` does not allocate a compatibility cache. The Qt Quick Shapes `RadialGradient` (focal point, spread modes, `ShapePath` fill) is not implemented.

### InnerShadow

`inner_shadow` is a separate arbitrary-alpha source effect, corresponding to
the useful subset of `Qt5Compat.GraphicalEffects.InnerShadow`. It provides
`source`, `color`, `radius`, `spread`, `horizontal_offset`, and
`vertical_offset`. The result keeps the source alpha exactly: shadow is
composed only inside glyphs, transparent images, or subtree shapes.

`samples`, `fast`, and `cached` are intentionally absent. They controlled
the old Qt shader implementation; Skia selects the blur implementation and
Circle automatically caches immutable source and output textures.

```cpp
#include <circle/inner_shadow.hpp>

auto source = root->add<rectangle>();
source->width = 180;
source->height = 64;
source->radius = 16;
source->opacity = 0.f;

auto inset = root->add<inner_shadow>();
inset->source = source;
inset->anchors.fill(source);
inset->radius = 14;
inset->spread = .35f;
inset->horizontal_offset = 3;
inset->vertical_offset = 4;
inset->color = color{0, 0, 0, 150};
```

As with `multi_effect`, the separate source is not automatically hidden.
An opacity of zero keeps its input behavior while avoiding a duplicate visual.

### Native ShaderEffect

`shader_effect` loads a local SkSL file through `fragment_shader`, with
`blending` (default true), read-only observable `status` (`uncompiled`,
`compiled`, `error`) and `log`. It uses Skia runtime shaders on raster and
Ganesh. Qt 6 `.qsb` packages and custom vertex shaders are not supported:
this is the native SkSL adaptation selected for Circle, not a Qt shader loader.

Register scalar/vector/matrix float uniforms with `set_uniform(name, values)`;
`set_uniform(name, color)` supplies premultiplied RGBA. `bind_uniform(name,
property)` follows a scalar property and disconnects safely when it dies.
An explicit `set_uniform` replaces that binding. Unknown names, incorrect
sizes and integer uniforms produce a diagnostic instead of an unchecked write.

`set_sampler(name, item)` captures an item through the same source proxy as
the built-in effects. Samplers evaluate in local item pixels, stretched to
the effect dimensions. Missing or cyclic inputs sample transparent pixels.
The source is observed but not owned or automatically hidden.

The optional `qt_Size` float2 uniform receives logical item width/height.
The optional `qt_Opacity` float uniform receives inherited presentation opacity;
when absent, Circle applies opacity to the shader output itself. Shader output
must be premultiplied.

```cpp
auto effect = root->add<shader_effect>();
effect->fragment_shader = "effects/tint.sksl";
effect->set_sampler("source", image);
effect->bind_uniform("amount", amount);
```

### Port compatibility effects

`conical_gradient` follows the Qt5Compat gradient API: `gradient`, `angle`,
center offsets and optional source-alpha mask. Angle zero starts at the top
and increases clockwise in normalized item coordinates. Like `radial_gradient`,
it draws directly; `cached` is a compatibility hint. It is not the separate
Qt Quick Shapes `ConicalGradient` value type.

`drop_shadow` supplies the Qt5Compat source, radius, color, spread, offsets,
transparent-border and cache API. `radius` initially follows `samples / 2`;
Skia chooses the blur kernel rather than using a literal sample count.
`opacity_mask` supplies `source`, `mask_source`, `invert` and `cached`, and
multiplies source alpha by mask alpha (or its inverse) without thresholding.

### MultiEffect properties

The property names map to Qt's camelCase names using Circle's snake_case:

| Group | Properties |
| --- | --- |
| Input | `source` |
| Bounds | `auto_padding_enabled`, `padding_rect`, read-only `item_rect` |
| Blur | `blur_enabled`, `blur`, `blur_max`, `blur_multiplier` |
| Shadow | `shadow_enabled`, `shadow_color`, `shadow_opacity`, `shadow_blur`, `shadow_horizontal_offset`, `shadow_vertical_offset`, `shadow_scale` |
| Color | `brightness`, `contrast`, `saturation`, `colorization`, `colorization_color` |
| Mask | `mask_enabled`, `mask_source`, `mask_threshold_min`, `mask_threshold_max`, `mask_spread_at_min`, `mask_spread_at_max`, `mask_inverted` |
| Diagnostic | read-only `has_proxy_source` |

Normalized amounts and thresholds are clamped to 0..1, brightness/contrast to
-1..1, and saturation to at least -1. Saturation above zero increases it.
The shadow uses the source's alpha, so glyphs, transparent images, and whole
subtrees are supported. Color adjustment, shadow composition, and alpha-mask
thresholding share one SkSL composition pass; blur uses Skia image filters.
Masks gate the complete result, including the shadow.

Auto-padding adds `blur_max * (1 + blur_multiplier)` on each side when blur
or shadow is enabled. As in Qt, shadow offset and scale are not automatically
included. `padding_rect` stores **left/top/right/bottom** margins in its
`x/y/width/height` fields, not an ordinary bounding rectangle. Manual padding
is added even with auto-padding disabled. Padding changes visual bounds, not
the public width/height or layout. Ancestor clipping can still clip effects.

`source` is not automatically hidden. Keep the original visible for an
intentional second copy, set its opacity to zero to preserve input, use
`shader_effect_source.hide_source`, or attach the effect through `layer.effect`.

```cpp
#include <circle/multi_effect.hpp>
#include <circle/text.hpp>

auto label = root->add<text>();
label->value = "Circle";
label->font.pixel_size = 64;
label->opacity = 0.f;

auto effect = root->add<multi_effect>();
effect->source = label;
effect->anchors.fill(label);
effect->shadow_enabled = true;
effect->shadow_blur = .8f;
effect->shadow_opacity = .5f;
effect->shadow_vertical_offset = 6.f;
effect->padding_rect = rect{0, 0, 0, 6};
```

For an attached effect, keep an owning handle. Source/effect references are
tracking pointers, not ownership transfers:

```cpp
auto effect = make_ptr<multi_effect>();
effect->shadow_enabled = true;
effect->shadow_vertical_offset = 4.f;
label->opacity = 1.f;
label->layer.enabled = true;
label->layer.effect = effect;
// Retain `effect` for as long as it should be attached.
```

Attached effects receive the layer's raw texture implicitly. Their own
`source`, geometry, visibility, and opacity are not used for that composition;
the layer owner's presentation applies. Destroying the effect restores plain
layer composition. An external consumer of the owner receives the raw layer
texture, not the attached effect's result.

## Capture and Cache Architecture

1. `item::render()` applies root presentation and chooses normal content or a
   layer. Custom subtree components override `render_content()` (as `flickable`
   does), leaving `render()` shared with capture and group opacity.
2. `render_source()` draws local content, skipping the root's presentation and
   its own layer. This prevents capturing a layer into itself.
3. `redraw()` increments the content revision and propagates `visual_changed`
   toward parents and effect consumers. Presentation-only changes leave the
   local content revision intact, but invalidate the parent's content.
4. `source_layer` validates bounds, polishes the subtree, and captures only
   when content/configuration changes or an update was explicitly requested.
5. `effect_source_proxy` reuses an enabled source layer, or a childless texture
   provider when no additional padding is needed. `image` publishes natural
   dimensions during polish and exposes its decoded snapshot directly.
   Otherwise the proxy owns a `shader_effect_source` for the requested bounds.
6. `multi_effect` caches composition by immutable input/mask images, geometry,
   DPR, and effect parameters. Changing brightness does not recapture source
   content. Multiple consumers can share one enabled source layer.

Like Qt's source proxy, MultiEffect configures an existing layer's capture
rectangle and smooth sampling. Consumers requesting different padding can
therefore reconfigure that layer and lose cache sharing. Use separate explicit
sources to isolate conflicting capture configurations. Padded explicit sources
currently take the conservative extra-proxy path rather than Qt's additional
matching-sourceRect optimization.

Weak source/effect references and scoped subscriptions handle replacement and
destruction. Reparenting transfers tree ownership and invalidates both old and
new ancestors. Reentrant notifications and capture-stack guards bound cycles.
All scene/property access remains on the UI thread.

## Backend Limits and Follow-up Work

- The default backend uses Skia Ganesh / OpenGL, including layers, blur, and
  SkSL composition. Raster remains an explicit option and initialization
  fallback. See [GPU Rendering](gpu-rendering.md) for selection, diagnostics,
  resource lifetime, recovery, DPR, and hardware tests.
- Gaussian blur uses approximately `sigma = radius / 3`. Qt uses a downsampled
  blur pyramid. API semantics are modeled on Qt, but exact blur pixels and
  performance are not equivalent. Behavioral/API correspondence and hardware
  acceleration take priority over reproducing Qt's exact kernel.
- Each offscreen allocation is limited to 16384 per dimension and 16,777,216
  pixels. Invalid/oversized requests render empty. Multiple intermediate
  surfaces can coexist. Ganesh has a 128 MiB resource cache budget, not a hard
  global VRAM limit.
- Window framebuffers, captures, and effect surfaces honor DPR. Physical
  pixel-size events do not change logical layout dimensions.
- General `ShaderEffect`, QSB/custom shader files, public texture sampler names,
  mipmaps, MSAA, wrap modes, and alternate texture formats are not implemented. `layer.effect` currently accepts `multi_effect` only.
- Further optimization should follow measurements on the GPU backend.
  A custom blur pyramid is not required for API correspondence. Frame-synchronized
  feedback can subsequently replace the current timer.

## Verification and Experiment

`test/effects_test.cpp` covers pixel output, opacity, clipping, masks, padding,
source replacement/destruction, reparenting, recursive snapshots, DPR, frozen
updates, direct image providers, and source capture reuse. Tests require no
window. The experiment opens a tabbed showcase with the effects gallery as
its first tab. A reproducible headless image of that tab can be generated
with:

```sh
CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy build/codex-debug/examples/experiments/circle-experiments \
    --snapshot /tmp/circle-effects.png
```

## Qt References

The implementation was compared with Qt 6.8.3, not Qt 5 GraphicalEffects:

- [Qt 6 compatibility Glow](https://doc.qt.io/qt-6/qml-qt5compat-graphicaleffects-glow.html)
- [Qt 6 compatibility RectangularGlow](https://doc.qt.io/qt-6/qml-qt5compat-graphicaleffects-rectangularglow.html)
- [Qt 6 compatibility RadialGradient](https://doc.qt.io/qt-6/qml-qt5compat-graphicaleffects-radialgradient.html)
- [Qt 6 compatibility InnerShadow](https://doc.qt.io/qt-6/qml-qt5compat-graphicaleffects-innershadow.html)
- [MultiEffect API](https://doc.qt.io/qt-6/qml-qtquick-effects-multieffect.html)
- [ShaderEffectSource API](https://doc.qt.io/qt-6/qml-qtquick-shadereffectsource.html)
- [Item layers](https://doc.qt.io/qt-6/qml-qtquick-item.html#item-layers)
- [Source proxy selection](https://github.com/qt/qtdeclarative/blob/v6.8.3/src/effects/qgfxsourceproxy.cpp)
- [Padding and effect uniforms](https://github.com/qt/qtdeclarative/blob/v6.8.3/src/effects/qquickmultieffect.cpp)
- [Composition shader](https://github.com/qt/qtdeclarative/blob/v6.8.3/src/effects/data/shaders/multieffect.frag)
- [ShaderEffectSource implementation](https://github.com/qt/qtdeclarative/blob/v6.8.3/src/quick/items/qquickshadereffectsource.cpp)

The SkSL composition is Circle's implementation of these semantics, not an
imported Qt shader.
