# Pixel

**Pixel** is a small, header-only C++20 library for software-rendered 2D graphics,
a lightweight UI layer, and a data-driven animation system.

It renders into an in-memory pixel buffer and presents that buffer either through
**SDL2** (desktop window) or directly into a Linux **framebuffer** (`/dev/fb0`).
Text is provided through **FreeType** and **Fontconfig**, including UTF-8, kerning,
and coverage-based blending.

This README is written for developers who want to understand, extend, or debug
the library — not just consume it.

---

## Table of contents

1. [Requirements](#requirements)
2. [Building](#building)
3. [Architecture overview](#architecture-overview)
4. [Include graph and header responsibilities](#include-graph-and-header-responsibilities)
5. [Quick start](#quick-start)
6. [Core namespaces](#core-namespaces)
7. [Window](#window)
8. [Drawable objects](#drawable-objects)
   - [Frame](#frame)
   - [Button](#button)
9. [Object primitives](#object-primitives)
   - [Shape](#shape)
   - [Text](#text)
10. [Colors](#colors)
11. [Animation system](#animation-system)
    - [Design goals](#design-goals)
    - [Animatable](#animatable)
    - [Animation data](#animation-data)
    - [Run and RunTarget](#run-and-runtarget)
    - [AnimationExecution](#animationexecution)
    - [LifetimeToken and object lifetime](#lifetimetoken-and-object-lifetime)
    - [Type checking](#type-checking)
    - [Numeric safety](#numeric-safety)
    - [Property reference](#property-reference)
12. [Transforms and opacity](#transforms-and-opacity)
13. [Render pipeline](#render-pipeline)
14. [Framebuffer backend](#framebuffer-backend)
15. [Performance notes](#performance-notes)
16. [Extending the library](#extending-the-library)
17. [Known limitations](#known-limitations)
18. [Troubleshooting](#troubleshooting)
19. [Project layout](#project-layout)

---

## Requirements

| Dependency | Purpose | CMake detection |
|---|---|---|
| C++20 compiler | Uses `if constexpr`, `requires` expressions and inline variables | `CMAKE_CXX_STANDARD 20` |
| CMake ≥ 3.16 | Build driver | `cmake_minimum_required` |
| SDL2 | Window, renderer, streaming texture, events | `find_package(SDL2 REQUIRED)` |
| FreeType | Glyph loading and rasterization | `find_package(Freetype REQUIRED)` |
| Fontconfig | Last-resort font family lookup | `pkg_check_modules(FONTCONFIG REQUIRED fontconfig)` |
| Bundled TTF fonts | Default `Inter`, `JetBrainsMono`, DejaVu fallbacks | `fonts/` + `PIXEL_FONT_DIR` |
| Linux framebuffer headers | TTY backend (`<linux/fb.h>`) | system headers |

On Debian/Ubuntu:

```bash
sudo apt install cmake g++ libsdl2-dev libfreetype6-dev \
                 libfontconfig1-dev pkg-config
```

---

## Building

```bash
cmake -S . -B build
cmake --build build
./build/Pixel
```

This uses the system SDL2 through `SDL2::SDL2` and FreeType through
`Freetype::Freetype`; Fontconfig libraries come from `pkg-config`. The result
is a normal dynamically linked executable:

```bash
file build/Pixel
ldd build/Pixel
```

You will see `dynamically linked` plus shared libraries such as `libSDL2-2.0`,
`libfreetype`, `libfontconfig`, `libstdc++` and `libc`.

The VS Code workspace provides three tasks:

- `CMake: Configure` — runs `cmake -S . -B build`
- `CMake: Build` — configures first, then builds the `Pixel` target
- `C/C++: g++ build active file` — a generated VS Code task; **do not use it for
  project sources**. It has no `-std=c++20`, no `-Iinclude -Isrc` and no
  SDL2/FreeType/Fontconfig flags, so it cannot compile any file of this repo.

If no build type is selected, `CMakeLists.txt` defaults to `Release`. The
per-pixel transform path is roughly eight times slower without optimisation;
pass `-DCMAKE_BUILD_TYPE=Debug` explicitly if you need debug symbols.

Because the project is header-only, a direct dynamic compile also works:

```bash
g++ -O3 -std=c++20 example/main.cpp \
    -Iinclude -Isrc \
    $(pkg-config --cflags --libs sdl2 freetype2 fontconfig) \
    -o Pixel
```

The executable target contains a single translation unit (`example/main.cpp`).
See [Known limitations](#known-limitations) before splitting it into several `.cpp`
files.

> **CMake details.** `project(Pixel)` does not restrict languages, so CMake also
> enables C. Fontconfig include directories are passed, but
> `FONTCONFIG_LIBRARY_DIRS` is not, which can break builds with a non-standard
> library path. `SDL2::SDL2` and `Freetype::Freetype` are assumed to exist;
> older CMake packages may expose only `${SDL2_LIBRARIES}` /
> `${FREETYPE_LIBRARIES}`.

---

## Architecture overview

```
                         ┌──────────────┐
                         │  pixel.hpp   │  public umbrella header
                         └──────┬───────┘
                                │
        ┌───────────────────────┼────────────────────────┐
        │                       │                        │
┌───────▼────────┐      ┌───────▼────────┐      ┌────────▼────────┐
│  UI layer      │      │  OBJ layer     │      │  IO layer       │
│  Window        │      │  Shape         │      │  Screen_        │
│  Drawable      │      │  Text          │      │  Framebuffer    │
│  Frame/Button  │      │  primitives    │      │  render()       │
│  Animation     │      │                │      │                 │
│  Run           │      │                │      │                 │
└───────┬────────┘      └───────┬────────┘      └────────┬────────┘
        │                       │                        │
        └───────────────────────┴────────────────────────┘
                                │
                     std::vector<std::uint32_t> pixels
                                │
                    SDL_UpdateTexture / framebuffer mmap
```

Key design decisions:

- **Header-only.** Almost everything is `inline` or defined inside a class, so
  no separate library artifact is produced. See
  [Known limitations](#known-limitations) for the one remaining namespace-scope
  variable.
- **Software framebuffer first.** All drawing writes to `std::uint32_t` pixels;
  SDL is only the presentational backend.
- **Separation of data and execution.** `Animation` is plain data;
  `AnimationExecution<T>` owns the clock and applies the values.
- **Non-owning UI relationships.** `Frame` points to its content (`Text`, `Shape`,
  `Button`); the content must outlive the frame that references it.
- **Weak lifetime tracking.** Animations never keep their target alive. See
  [LifetimeToken](#lifetimetoken-and-object-lifetime).

---

## Include graph and header responsibilities

| Header | Responsibility | Notable dependencies |
|---|---|---|
| `include/pixel.hpp` | Umbrella include; aliases `Pixel::Screen`, `Pixel::Shape` | all public subsystems |
| `include/color.hpp` | `Color::RGB_*` / `Color::RGBA_*` constants | — |
| `include/help.hpp` | global `::Help::isDISPLAY()` and Linux system includes (`<linux/fb.h>`) | `color.hpp` |
| `src/lifetime.hpp` | `Pixel::LifetimeToken` | `<memory>` |
| `src/transform.hpp` | `Pixel::Rotation`, `Pixel::Scale`, `Pixel::Transform` | — |
| `src/transformed.hpp` | `Pixel::TransformedTarget<T>` render adapter | `transform.hpp` |
| `src/obj/obj.hpp` | `Object`, `Shape`, rectangle/line/circle helpers, circle deformation, `OBJ::Help::objects` / `Help::render()` / `Help::fillPolygon()` | `screen.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/obj/obj2.hpp` | `rounded()` polygon generation, `ShapeType`, `OBJ::draw()` | `obj.hpp` |
| `src/obj/text.hpp` | `OBJ::Text`, `FontPreset` presets, FreeType runtime, Fontconfig fallback | `obj2.hpp` |
| `src/IO/screen.hpp` | `_Screen::Screen_`, framebuffer mmap backend | `help.hpp` |
| `src/IO/render.hpp` | `Pixel::IO` object list and `render()` (see note below) | `screen.hpp`, `text.hpp` |
| `src/UI/window.hpp` | `Animatable`, `Drawable`, `Window` | SDL2, `help.hpp` |
| `src/UI/button.hpp` | `UI::Button` | `window.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/UI/frame.hpp` | `UI::Frame` | `button.hpp`, `obj.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/UI/animation.hpp` | `UI::Animation` — data only | `color.hpp` |
| `src/UI/run.hpp` | Interpolation, `AnimationExecution`, `RunTarget`, `Run` | `animation.hpp`, `frame.hpp`, `window.hpp` |

> **Two object queues exist today.** `Pixel::OBJ::Help::objects` in `obj.hpp`
> is `inline` and has a working `Help::render(_Screen::Screen_&)`. The
> `Pixel::IO` queue in `render.hpp` is not `inline` and its `addPixel()` stores
> `{x, y, color}` in an `Object{x, y, width, height, color}`, so width becomes
> the color and height stays `0` — `Pixel::IO::render()` therefore draws
> nothing. Prefer the framebuffer primitives directly, or fix `addPixel()`
> before using this queue.

### Why the UI includes are layered this way

`window.hpp` must not include `animation.hpp`, and `animation.hpp` must not
include `frame.hpp`. `Frame` and `Button` depend on `Window` (they register
themselves via `Window::addObject()`), while `AnimationExecution<T>` needs
complete `Frame`/`Button`/`Shape` types.

The resolution is:

1. `window.hpp` knows only the abstract `Animatable` interface.
2. `animation.hpp` knows only plain data.
3. `run.hpp` sits at the top of the UI stack and includes both.

This breaks the cycle. Every header is independently compilable **once**;
`src/obj/obj2.hpp` currently has no include guard, so including it twice in the
same translation unit fails with redefinition errors. Include `pixel.hpp`
instead, or add `#pragma once` to `obj2.hpp`.

---

## Quick start

```cpp
#include "pixel.hpp"
#include "color.hpp"

int main() {
    Pixel::UI::Window window(800, 600);

    if (!window.init())   return 1;
    if (!window.create()) return 1;

    window.setName("Pixel");

    Pixel::OBJ::Text text(40, 40, "Hello Pixel");
    text.color = Color::RGBA_WHITE;

    Pixel::UI::Frame frame(window);
    frame.bounds = {40, 40, 200, 60};
    frame.content.text = &text;

    Pixel::UI::Animation anim;
    anim.position = {true, 40, 40, 400, 300};
    anim.color    = {true, Color::RGBA_RED, Color::RGBA_BLUE};
    anim.duration = 2000;
    anim.loop     = true;

    Pixel::UI::Run run(window);
    run << frame << anim;

    while (window.running) {
        window.update();
        window.render();
    }

    window.close();
    return 0;
}
```

A fuller example covering all three animation targets is in `example/main.cpp`.

> **Use `RGBA_*` for text and animated colors.** The `RGB_*` constants are
> `0x00RRGGBB` (alpha byte `0`). `Text::blendPixel()` skips pixels whose source
> alpha is `0`, so assigning e.g. `Color::RGB_RED` to `Text::color` makes the
> glyphs disappear. Other paths disagree: `TransformedTarget` and
> `Screen_::setPixel()` treat alpha `0` as opaque, while a direct
> `rectangle()` write leaves alpha `0` in the ARGB8888 texture (transparent).

---

## Core namespaces

| Namespace | Contents |
|---|---|
| `Pixel` | `Screen`, `Shape`, `Rotation`, `Scale`, `Transform`, `TransformedTarget`, `LifetimeToken` |
| `Pixel::UI` | `Window`, `Drawable`, `Animatable`, `Frame`, `Button`, `Animation`, `Run` |
| `Pixel::OBJ` | `Shape`, `Object`, `Text`, `ShapeType`, `rectangle()`, `line()`, `circle()`, `rounded()`, `draw()` |
| `Pixel::OBJ::Help` | `objects`, `render()`, `fillPolygon()` — a second, working object queue |
| `Pixel::IO` | `objects`, `addPixel()`, `render()`, `clear()` |
| `_Screen` | `Screen_`, framebuffer `Init` |
| `Color` | `RGB_*` and `RGBA_*` constants |

---

## Window

`Pixel::UI::Window` owns the SDL resources, the pixel buffer, the drawable list,
and the animation list.

### Construction and lifecycle

| Member | Type | Notes |
|---|---|---|
| `width`, `height` | `const int` | set in the constructor; the pixel buffer is sized from them |
| `pixels` | `std::vector<std::uint32_t>` | `width * height` entries |
| `bgColor` | `std::uint32_t` | fill value for `clear()` |
| `name` | `std::string` | default `"Pixel"`; used as the SDL window title |
| `running` | `bool` | set by `create()`, cleared on `SDL_QUIT` or `close()` |

```cpp
bool init();                      // SDL_Init(SDL_INIT_VIDEO)
bool create();                    // window + renderer + streaming texture
void setName(const std::string&); // updates the live SDL title if present
void close();                     // destroys SDL resources, clears animations
```

`create()` calls `init()` if it has not already succeeded. `close()` is also
called from the destructor; calling it twice is safe.

Additional lifecycle caveats:

- `create()` requests `SDL_RENDERER_ACCELERATED` only; there is no software
  fallback. On headless/GPU-less systems it returns `false` (set
  `SDL_RENDER_DRIVER=software` to work around this).
- `create()` is not idempotent and does not clean up partially created
  resources: if renderer or texture creation fails, the already created window
  stays allocated, and a retry overwrites the pointer.
- `close()` calls `SDL_Quit()`, which is process-global. With two `Window`
  instances, closing one breaks the other; a shared init/shutdown guard is not
  implemented yet.
- `Window` is copyable (it has no deleted copy constructor), but it owns raw
  SDL handles. Copying it leads to double destruction in `close()`.

### Per-frame work

```cpp
void update();
void render();
```

`update()` performs, in order:

1. `SDL_PollEvent()` — handles `SDL_QUIT`, mouse motion and left button state.
2. `Drawable::update(*this)` for every registered drawable.
3. `Animatable::update()` for every animation.
4. Removes animations for which `finished()` returns `true`.

`render()` performs:

1. `clear()` the pixel buffer with `bgColor`.
2. `Drawable::draw(*this)` for every registered drawable.
3. `SDL_UpdateTexture()` from `pixels.data()`.
4. `SDL_RenderClear()`, `SDL_RenderCopy()`, `SDL_RenderPresent()`.

`render()` does not check `texture` or `renderer` beforehand. Calling it
before a successful `create()` or after `close()` passes null handles to SDL.

### Pixel and object access

```cpp
bool setPixel(unsigned int x, unsigned int y, std::uint32_t color);
bool getPixel(unsigned int x, unsigned int y, std::uint32_t& color) const;
void clear();

bool addObject(Drawable* object);  // deduplicates by pointer
```

`setPixel()` treats out-of-bounds coordinates as a successful no-op;
`getPixel()` returns `false` for out-of-bounds coordinates. Both require
`initialized == true`, i.e. `init()` must have succeeded first.

`addObject()` only registers a `Drawable*`; there is intentionally no
`removeObject()` yet. A `Frame` or `Button` destroyed before its `Window`
leaves a dangling pointer behind, and the next `update()`/`render()` calls
into freed memory. Keep every registered drawable alive for at least as long
as the window.

### Input state

`mouseX`, `mouseY`, `mouseLeftDown`, `mousePressed`, `mouseReleased`.
`mousePressed` / `mouseReleased` are edge flags reset at the start of every
`update()`; `mouseLeftDown` is refreshed from `SDL_GetMouseState()`.

`SDL_GetMouseState(&mouseX, &mouseY)` runs after event polling and overwrites
the coordinates taken from motion/button events. The window is created with
`SDL_WINDOW_RESIZABLE`, but `pixels` and the SDL texture keep the construction
size, so after a resize the mouse coordinates no longer map to pixel
coordinates and button hit-testing becomes wrong.

### Animation management

```cpp
std::vector<std::unique_ptr<Animatable>> animations;
void addAnimation(std::unique_ptr<Animatable> animation);
```

Animations are owned by the window. Prefer creating them through
[`Run`](#run-and-runtarget), which constructs the correct `AnimationExecution<T>`
and transfers ownership.

---

## Drawable objects

`Drawable` is the interface for anything the window draws and updates:

```cpp
struct Drawable {
    virtual void draw(Window& window) = 0;
    virtual void update(Window&) {}
    virtual ~Drawable() = default;
};
```

### Frame

`Pixel::UI::Frame` is a container with bounds, state, and content pointers.
The constructor takes a `Window&` and immediately calls `window.addObject(this)`.

```cpp
Pixel::UI::Frame frame(window);

frame.bounds = {x, y, width, height};  // int, int, unsigned, unsigned
frame.state.visible = true;
frame.state.enabled = true;
frame.metadata.name = "myFrame";

frame.content.text   = &text;    // OBJ::Text*
frame.content.button = &button;  // UI::Button*
frame.content.shape  = &shape;   // OBJ::Shape*
frame.content.shapeType = Pixel::UI::Frame::Content::ShapeType::rounded;
```

| `ShapeType` | Rendering function |
|---|---|
| `_auto`, `rectangle` | `OBJ::rectangle()` |
| `circle` | `OBJ::circle()` |
| `rounded` | `OBJ::rounded()` |

> **Content gaps:** `Frame::drawContent()` draws `content.text` and
> `content.shape` only — `content.button` is never rendered by the frame. A
> button stored there must be registered with the window separately. Text is
> drawn before the shape, so a filled shape covers the label.

`Frame::update()` copies its bounds onto `content.button` and `content.shape`.
This is why animating a frame's position also moves its content, while
animating a shape directly is applied **after** the frame update in the same
frame (animations run after drawables).

For `ShapeType::rounded`, updating `x/y/width/height` is not enough:
`OBJ::rounded()` uses the absolute coordinates in `shape.bodyCorner`, so a
rounded shape attached to a frame renders nothing until you fill those corners
yourself. Also note that animation writes through `content.text`,
`content.shape` and `content.button` check only the frame's own lifetime token;
the content objects must outlive both the frame and their animations.

Additional animatable properties on `Frame`:

```cpp
Pixel::Rotation rotation;   // x, y, z in degrees (z drives 2D rotation)
Pixel::Scale    scale;      // x, y factors (rendered)
float           opacity;    // 0..1 (rendered)
float           cornerRadius;
```

`Frame::cornerRadius` is stored and can be animated, but `Frame::draw()` does
not consume it. The animation engine additionally writes the interpolated
value into `content.button.style.cornerRadius` and
`content.shape.bodyCorner[].radius`; the frame field itself has no rendering
effect today.

`Frame::transform()` builds a `Pixel::Transform` whose pivot is the centre of
`bounds`. When it is active, `draw()` wraps the window in a
`TransformedTarget` and renders all content through it. See
[Transforms and opacity](#transforms-and-opacity).

### Button

`Pixel::UI::Button` is a `Drawable` with hit-testing and an optional callback.

```cpp
Pixel::UI::Button button;
button.setWindow(window);     // sets Button::activeWindow
button.create();              // uses activeWindow
// or: button.create(window);

button.bounds = {40, 140, 160, 50};
button.metadata.name = "OK";
button.text.text    = "Click me";
button.text.size    = 18;
button.text.center  = true;
button.style.color  = Color::RGBA_DARKGREEN;
button.style.rounded = true;
button.style.cornerRadius = 12.0f;
button.action.onClick = []() { /* ... */ };
```

| Group | Fields |
|---|---|
| `bounds` | `x`, `y`, `width`, `height` |
| `text` | `text`, `size`, `color`, `disabledColor`, `center`, `font` (`FontPreset`) |
| `style` | `color`, `hoverColor`, `pressedColor`, `disabledColor`, `rounded`, `smooth`, `cornerRadius` |
| `state` | `hover`, `leave`, `click`, `lclick`, `pressed`, `enabled`, `visible` |

`button.text.font` selects the label's `FontPreset`; changing it is applied on
the next draw.

`Button` is **not copyable** (it owns a `std::unique_ptr<OBJ::Text>` for its
runtime label). It is currently still implicitly movable, but moving a
registered button is unsafe: `Window::objects` keeps pointing at the old
address and active animations keep the old pointer while the lifetime token
moves. Treat buttons as non-movable and return them by reference, not by value:

```cpp
Pixel::UI::Button& makeButton(Pixel::UI::Window& window) {
    static Pixel::UI::Button button;
    button.create(window);
    return button;
}
```

Use `clone()` when an actual copy is needed. It copies all settings and gives
the copy a fresh lifetime token, but does not register it with a window:

```cpp
std::unique_ptr<Pixel::UI::Button> copy = button.clone();
copy->create(window);
```

`Button` also carries `rotation`, `scale`, and `opacity`. Its `draw()` uses the
same `TransformedTarget` path as `Frame` when any of them is active. The pivot
is the centre of `bounds`.

> **Note:** hit-testing in `Button::update()` uses the untransformed `bounds`.
> Rotated or scaled buttons still respond to input in their original rectangle.

Further caveats:

- `setWindow()` only changes the static `Button::activeWindow`. A button that
  was already created keeps its old `boundWindow_` registration.
- `activeWindow` is global state shared by all buttons and can dangle when
  that window is destroyed. Prefer `create(window)` explicitly.
- `create(window)` can register the same button with several windows while
  `boundWindow_` remembers only the last one.
- `clone()` copies transient `state` flags (`hover`, `pressed`, `click`, ...),
  so a freshly cloned button may start in a pressed state.
- `action.onClick` is invoked inside `Window::update()` while iterating over
  the window's `objects`. A callback that destroys a drawable or adds new
  objects/animations invalidates that iteration. Defer such work to after the
  update pass.

---

## Object primitives

### Shape

`Pixel::OBJ::Shape` is the shared geometry/color carrier for rectangles,
circles, rounded polygons, and UI content.

```cpp
struct Shape : public Pixel::LifetimeToken {
    unsigned int x, y;
    unsigned int width, height;
    std::uint32_t color;
    bool isFilled;
    bool smooth;

    struct CirclePoint { ... };
    struct Point { float x, y, radius; };

    std::vector<Point> bodyCorner;
    std::array<CirclePoint, 360> corner;
    unsigned int circleInfluence;

    Pixel::Rotation rotation;
    Pixel::Scale scale;
    float opacity;

    Pixel::Transform transform() const;  // pivot from bodyCorner or bounds

    // copy/assign get a fresh lifetime token
};
```

Rendering helpers:

```cpp
template<typename Target>
bool rectangle(Target& screen, const Shape& shape, std::uint32_t color);

template<typename Target>
bool rectangle(Target& screen, const Shape& shape);

template<typename Target>
bool line(Target& screen, int x1, int y1, int x2, int y2, std::uint32_t color);

bool initializeCircle(Shape& shape);
bool updateCircleDeformation(Shape& shape);
bool resetCircle(Shape& shape);
bool deformCircle(Shape& shape, unsigned int point,
                  float newRadius, unsigned int influence);

template<typename Target>
bool circle(Target& screen, Shape& shape);

template<typename Target>
bool rounded(Target& screen, Shape& shape);

// Transform-aware dispatch (obj2.hpp)
enum class ShapeType { rectangle, circle, rounded };

template<typename Target>
bool draw(Target& screen, Shape& shape,
          ShapeType type = ShapeType::rectangle);
```

`OBJ::draw()` is the recommended entry point when a shape may carry a
transform. It checks `shape.transform().active()` and, if needed, routes all
output through a `TransformedTarget`. The lower-level `rectangle()` /
`circle()` / `rounded()` helpers keep their old behaviour and ignore transform
fields.

Notes for developers:

- `circle()` keeps 360 control points. `updateCircleDeformation()` is
  **O(360²)** per call because every point considers every changed point.
- `deformCircle()` expects a 1-based point index (`1..360`).
- `rounded()` uses the **absolute** coordinates in `bodyCorner`; unlike
  `rectangle()`, it does not use `shape.x` / `shape.y`.
- `smooth = true` selects the coverage-based antialiasing path.
- The smooth blenders in `circle()` and `rounded()` currently ignore the
  source color's alpha byte and emit `0xFF…`, so semi-transparent `RGBA_*`
  colors become opaque in smooth mode.
- The non-filled smooth outline of `rounded()` can count a sample once per
  nearby edge, so coverage may exceed `TOTAL` at corners and produce wrong
  colours.
- The smooth circle path contains a redundant first supersampling pass whose
  result is discarded before the real coverage pass runs; it costs roughly
  2× as much as necessary.
- `resetCircle()` restores the stored base radii; it is listed above but not
  demonstrated in the example.
- `OBJ::draw()` wraps the target only when the shape transform is active. When
  a `Frame` is already transformed, `Frame::drawShape()` passes its adapter as
  the target and the shape's own transform is not applied a second time.

### Text

`Pixel::OBJ::Text` wraps a FreeType face and a Fontconfig lookup.

```cpp
Pixel::OBJ::Text text(40, 40, "Hällo — UTF-8",
                      Pixel::OBJ::FontPreset::Inter);
text.size  = 24;
text.color = Color::RGBA_WHITE;

bool ready = text.isReady();
text.setFont(Pixel::OBJ::FontPreset::JetBrainsMono);
text.setFont("DejaVu Sans");  // direct path / family still works
text.setSize(32);

int ascender, descender;
text.getVerticalMetrics(ascender, descender);
int w = text.getWidth();

text.draw(window);
```

Predefined presets live in `fonts/` and can be chosen per object or globally
for all `Text`/`Button` labels created afterwards:

```cpp
Pixel::OBJ::Text::setDefaultFont(Pixel::OBJ::FontPreset::Inter);
```

| Preset | File | Notes |
|---|---|---|
| `Inter` | `Inter-Regular.ttf` | default "normal" font |
| `JetBrainsMono` | `JetBrainsMono-Regular.ttf` | monospace |
| `Sans` | `DejaVuSans.ttf` | automatic fallback if a preset is missing |
| `Mono` | `DejaVuSansMono.ttf` | sans monospace |
| `Serif` | `DejaVuSerif.ttf` | serif |

CMake passes `PIXEL_FONT_DIR`; direct builds fall back to `PIXEL_FONTS_DIR`
or `fonts/`, `../fonts/`, `../../fonts/` relative to the working directory.

Good font choices beyond the bundled presets:

- **UI:** `Inter` (modern, readable at 12–20 px), `DejaVu Sans` (very complete
  fallback), `Noto Sans` (broad Unicode coverage).
- **Monospace/HUD:** `JetBrains Mono`, `DejaVu Sans Mono`, or
  `Noto Sans Mono CJK` for Chinese/Japanese/Korean text.
- **Pixel/retro:** `Press Start 2P` (8/16/24 px), `Silkscreen` (8/16 px),
  `VT323`, `Pixelify Sans`. These are not bundled; install them into
  `~/.local/share/fonts` and run `fc-cache -f`, or pass a direct path.

`Text::size` is a real pixel size (`FT_Set_Pixel_Sizes`). Use integer
multiples of a pixel font's native size to keep the edges sharp. Always use
`RGBA_*` colours for text: `RGB_*` has alpha `0` and is invisible here.

`clone()` returns an independent copy with its own FreeType face, the same
font, value, size, color and position:

```cpp
std::unique_ptr<Pixel::OBJ::Text> copy = text.clone();
copy->size = 32;
```

Implementation details:

- A process-wide `FontRuntime` owns the `FT_Library`.
- `FT_Set_Pixel_Sizes()` is cached: it runs on font changes and when `size`
  differs from the size applied to the face. Repeated `draw()`,
  `getWidth()` and `getVerticalMetrics()` calls reuse it, including when UI
  code assigns `text.size` directly each frame.
- Bundled preset files are tried first (`PIXEL_FONT_DIR`, `PIXEL_FONTS_DIR`,
  relative `fonts/`). If a preset file is missing, DejaVu Sans is used;
  Fontconfig's `FcFontMatch()` is only a last resort. UTF-8 decoding and
  kerning are unchanged.
- UTF-8 is decoded manually (`decodeUTF8`), malformed sequences become `U+FFFD`.
- Kerning and grayscale/mono glyph bitmaps are supported; `blendPixel()`
  composites using source and destination alpha.
- `Text` is non-copyable and non-movable; use `clone()`, allocate it, or keep
  it by reference.
- `blendPixel()` returns early when the source alpha byte is `0`, so `RGB_*`
  colours are invisible for text. Use `RGBA_*` values (see [Colors](#colors)).
- Fontconfig is initialised through `FcInit()` inside `findFont()` but
  `FcFini()` is never called; LeakSanitizer reports a small process-lifetime
  leak from this.

---

## Colors

Colors are plain `std::uint32_t`.

| Constant family | Layout | Example |
|---|---|---|
| `Color::RGB_*` | `0xRRGGBB` | `Color::RGB_RED` = `0xFF0000` |
| `Color::RGBA_*` | `0xAARRGGBB` | `Color::RGBA_WHITE` = `0xFFFFFFFF` |

The SDL texture uses `SDL_PIXELFORMAT_ARGB8888`, so pass `RGBA_*` values when
alpha matters. Interpolation works on all four bytes independently and clamps
each channel to `0..255`.

There is also a `Color::RGB(r, g, b)` / `Color::RGBA(r, g, b, a)` helper pair.
Note the inconsistency: `Color::RGB(255, 255, 255)` returns `0xFFFFFFFF`
(opaque), while the constant `Color::RGB_WHITE` is `0xFFFFFF` (alpha `0`).

Alpha `0` is not handled uniformly today:

| Path | Alpha byte `0` means |
|---|---|
| `Text::blendPixel()` | skip drawing (invisible) |
| `rectangle()` writing into `Window::pixels` | transparent in the ARGB8888 texture |
| `TransformedTarget::setPixel()` | opaque |
| `Screen_::setPixel()` | opaque |

Prefer explicit `RGBA_*` values with a non-zero alpha byte whenever the result
is visible. `Animation::color.start/end` also default to `Color::RGB_WHITE`
(alpha `0`), so set both fields when enabling a colour animation.

---

## Animation system

### Design goals

1. Declarative: describe *what* changes, not *how* to tick.
2. Safe: refuse unsupported types at compile time, clamp all numeric values.
3. Non-owning: animations never extend the lifetime of their target.
4. Automatic cleanup: finished animations are removed from `Window`.
5. Composable: multiple animations can be attached to one object.

### Animatable

Declared in `src/UI/window.hpp`:

```cpp
struct Animatable {
    virtual ~Animatable() = default;
    virtual void update() = 0;
    virtual bool finished() const { return false; }
};
```

`AnimationExecution<T>` implements both methods. `Window` stores
`std::unique_ptr<Animatable>` and removes entries whose `finished()` is `true`
after each `update()`.

### Animation data

`src/UI/animation.hpp` is intentionally free of behavior. Every property is an
anonymous struct with `enabled`, `start`, and `end` fields:

```cpp
Pixel::UI::Animation anim;

anim.position     = {true, 40, 40, 400, 300};   // int x/y
anim.size         = {true, 200, 60, 300, 100}; // unsigned width/height
anim.color        = {true, Color::RGBA_RED,
                          Color::RGBA_BLUE};   // uint32_t
anim.cornerRadius = {true, 0.0f, 12.0f};        // float
anim.textSize     = {true, 18, 48};             // unsigned
anim.visibility   = {true, true, false};        // bool start/end
anim.enabled      = {true, true, true};         // bool start/end
anim.rotation     = {true, 0,0,0, 0,0,360};     // float x/y/z
anim.scale        = {true, 1,1, 2,2};           // float x/y
anim.opacity      = {true, 0.0f, 1.0f};         // float

anim.duration = 2000;  // milliseconds
anim.loop     = false;
```

Disabled properties are never written. Defaults for all `enabled` flags are
`false`, so an empty `Animation` does nothing.

### Run and RunTarget

```cpp
struct Run {
    explicit Run(Window& window);

    template<typename T>
    RunTarget<T> operator<<(T& object);
};

template<typename T>
struct RunTarget {
    Window& window;
    T& object;

    RunTarget<T>& operator<<(const Animation& animation);
};
```

Usage:

```cpp
Pixel::UI::Run run(window);

run << frame << animation;              // single animation
run << button << moveAnim << colorAnim; // chained
run << shape << animation;
```

`operator<<` is left-associative: `(run << frame)` yields a `RunTarget<Frame>`,
and the second `<<` attaches an animation. `RunTarget::operator<<` returns
`*this`, so several animations can be chained.

Each call creates an `AnimationExecution<T>` with
`std::make_unique` and transfers it to `Window::addAnimation()`.

### AnimationExecution

Located in `src/UI/run.hpp`.

```cpp
template<typename T>
class AnimationExecution : public Animatable;
```

Lifecycle:

1. **Construction** — stores `T*`, copies the `Animation`, captures the object's
   lifetime token, records `steady_clock::now()`, and calls `apply(0.0)`
   immediately so start values are visible in the same frame.
2. **duration == 0** — calls `apply(1.0)` and marks itself finished right away.
3. **update()** — computes elapsed milliseconds, derives
   `t = clamp(elapsed / duration, 0, 1)`, calls `apply(t)`.
4. **Completion** — at `t >= 1`, either resets `startTime_` (when `loop` is
   `true`) or sets `finished_ = true` so `Window` removes it.
5. **Expired target** — if the lifetime token is gone, the execution clears
   `object_`, marks itself finished, and never dereferences the pointer again.

For `loop == true`, `startTime_` is reset to the current time at `t >= 1`. The
overshoot beyond `duration` is discarded, so each cycle is up to one frame
longer and the animation snaps from end value back to start value.

`apply(double t)` is implemented with `if constexpr` branches for `Frame`,
`Button`, and `OBJ::Shape`. A generic inner lambda `transform()` applies
rotation, scale, and opacity to the target and — for `Frame` — also to its
`content.shape` and `content.button`.

### LifetimeToken and object lifetime

Declared in `src/lifetime.hpp`:

```cpp
struct Pixel::LifetimeToken {
    LifetimeToken();
    LifetimeToken(const LifetimeToken&);            // fresh token
    LifetimeToken& operator=(const LifetimeToken&); // fresh token
    LifetimeToken(LifetimeToken&&) noexcept;        // transfers token
    std::weak_ptr<const char> lifetime() const noexcept;
};
```

`Frame`, `Button`, and `OBJ::Shape` derive from it. An animation stores only
the `weak_ptr`. When an object is destroyed, its `shared_ptr` control block is
destroyed, the weak pointer expires, and the next `update()` stops the
animation safely.

Consequences for application code:

- Keep the animated object alive for at least as long as the animation should
  run. Stack objects declared before `Run` usage are fine.
- Do not return animated objects or their containers from helper functions by
  value if `Button` is involved — it is non-copyable. See [Button](#button).
- Copying a `Shape` gives the copy a new token; animations attached to the
  original will stop after the original is reassigned or destroyed.
- Moving an animated object is unsafe: `LifetimeToken`'s move constructor
  transfers the existing `shared_ptr`, so the token does **not** expire and the
  animation keeps running, but `AnimationExecution::object_` still points at
  the old address. Treat animated objects as non-movable once animations are
  attached, just as with registered buttons.
- `Window::close()` clears all animations before SDL resources are destroyed.

### Type checking

`src/UI/run.hpp` defines a trait:

```cpp
template<typename T> struct IsAnimationTarget : std::false_type {};

template<> struct IsAnimationTarget<Frame>     : std::true_type {};
template<> struct IsAnimationTarget<Button>    : std::true_type {};
template<> struct IsAnimationTarget<OBJ::Shape>: std::true_type {};
```

`static_assert(IsAnimationTargetV<T>, ...)` appears in `Run::operator<<`,
`RunTarget`, and `AnimationExecution`. Unsupported types fail at compile time:

```
error: static assertion failed: Pixel::UI::Run supports only Frame, Button and OBJ::Shape
```

`IsAnimationTargetV` strips cv-qualifiers, so `const Frame` passes the static
assertions, but `AnimationExecution<const Frame>` fails later at the first
field write. Only animate non-const objects.

### Numeric safety

All interpolation is performed in `double`, then converted with explicit
clamping:

| Helper | Behavior |
|---|---|
| `finiteOr(v, fallback)` | returns `fallback` for `NaN`/infinity |
| `interpolate(a, b, t)` | `a + (b - a) * t` in `double` |
| `interpolateToInt` | truncates and clamps to `int` range |
| `interpolateToUnsigned` | rounds and clamps to `0 .. UINT_MAX` |
| `interpolateToFloat` | clamps to the `float` range |
| `toOpacity` | clamps to `0 .. 1` |
| `interpolateColor` | interpolates each byte, rounds, clamps `0..255` |

`interpolateToInt()` does not round: animating `0 → 255` at `t = 0.5` yields
`127`, not `128`.

This avoids two common bugs: unsigned wraparound when `end < start`, and
undefined behavior from converting out-of-range floating-point values to
integers.

### Property reference

| Property | Value type | `Frame` | `Button` | `Shape` | Target field(s) |
|---|---|:---:|:---:|:---:|---|
| `position` | `int` x/y | ✓ | ✓ | ✓ | `bounds.x/y`, `Shape::x/y` (clamped ≥ 0) |
| `size` | `unsigned` w/h | ✓ | ✓ | ✓ | `bounds.width/height`, `Shape::width/height` |
| `color` | `uint32_t` | ✓ | ✓ | ✓ | content shape/button/text color, `style.color`, `Shape::color` |
| `cornerRadius` | `float` | ✓ | ✓ | ✓ | `Frame::cornerRadius`, content radii, `style.cornerRadius`, `bodyCorner[].radius` |
| `textSize` | `unsigned` | ✓ | ✓ | — | `OBJ::Text::size`, `Button::text.size` |
| `visibility` | `bool` | ✓ | ✓ | — | `state.visible` |
| `enabled` | `bool` | ✓ | ✓ | — | `state.enabled` |
| `rotation` | `float` x/y/z | ✓ | ✓ | ✓ | `Pixel::Rotation` |
| `scale` | `float` x/y | ✓ | ✓ | ✓ | `Pixel::Scale` |
| `opacity` | `float` 0..1 | ✓ | ✓ | ✓ | `float opacity` |

Property nuances:

- For `Shape`, negative `position` start/end values are clamped to `0` before
  interpolation (`Shape::x/y` are `unsigned`), so a path from `-100` to `100`
  actually starts at `0`.
- For `Button`, `color` updates only `style.color` (the fill). The label keeps
  its own `text.color`; on a `Frame`, `color` updates an explicitly assigned
  `content.text`, but not a `Button`'s internal label.
- For `Frame`, `cornerRadius` is written to the frame field but has no
  rendering effect; see [Frame](#frame). On `Button`, only `style.cornerRadius`
  is written, which matters only when `style.rounded` is enabled.

Boolean properties use `start` until `t >= 1`, then switch to `end`.
`rotation`, `scale`, and `opacity` are interpolated and then consumed by the
renderer via `TransformedTarget`. See [Transforms and opacity](#transforms-and-opacity).

---

## Transforms and opacity

### `Pixel::Transform`

Declared in `src/transform.hpp`, this is the runtime description handed to the
render adapter:

```cpp
struct Pixel::Transform {
    Pixel::Rotation rotation;   // degrees; only z affects 2D output
    Pixel::Scale scale;         // x/y factors (1 = unchanged)
    float opacity = 1.0f;       // 0 = invisible, 1 = fully opaque
    float pivotX = 0.0f;
    float pivotY = 0.0f;
    std::uint32_t background = 0xFF000000u;  // premultiply target here

    bool active() const;
    void apply(float x, float y, float& outX, float& outY) const;
};
```

`active()` is true when `rotation.z != 0`, a scale factor differs from `1`, or
opacity differs from `1`. Only then does the adapter take the slower path.

`apply()` scales around the pivot first, then rotates by `rotation.z`:

```
out = pivot + rotate(scale * (point - pivot), rotation.z)
```

`rotation.x` and `rotation.y` are stored but reserved for a future 3D path;
they do not affect the 2D buffer today.

### How pivots are chosen

| Source | Pivot |
|---|---|
| `Frame` | centre of `frame.bounds` |
| `Button` | centre of `button.bounds` |
| `Shape` with `bodyCorner` | centroid of the `bodyCorner` points |
| `Shape` without `bodyCorner` | centre of `x/y/width/height` |

Each type exposes a `transform()` const method that produces a ready-to-use
`Pixel::Transform`.

### `Pixel::TransformedTarget<Target>`

`src/transformed.hpp` defines a thin adapter that mimics the usual target
interface (`initialized`, `width`, `height`, `setPixel()`, `getPixel()`) but
maps every source pixel through a `Transform`:

```cpp
Pixel::TransformedTarget<Pixel::UI::Window> adapted(window, transform);
OBJ::rectangle(adapted, shape);   // rotated / scaled / faded output
```

Implementation details:

- **Source-space buffer.** Primitives draw into a pooled RGBA buffer the size
  of the target. `setPixel()` composites into that buffer; only touched pixels
  are tracked, so no full-frame clear is needed on buffer reuse. The adapter
  acquires the full-size buffer even for an inactive transform, but then
  forwards `setPixel()`/`getPixel()` straight to the target and `flush()` does
  nothing.
- **Inverse resampling.** `flush()` walks only the destination bounds of the
  touched source rectangle and maps each destination pixel back through the
  inverse of `Transform::apply()`. The four neighbouring source texels are
  bilinearly interpolated. Because the output raster is sampled directly,
  rotated shapes develop **no holes** inside the transformed footprint and
  there is no checkerboard of overlapping splats.
- **Touched-region only.** Writes outside the buffer are skipped, and source
  samples outside the buffer are transparent. Pixels whose sampled alpha ends
  up `0` are not written to the target, so the guarantee is coverage of the
  transformed footprint, not that every destination pixel is filled.
- **Fast inner loop.** The inverse affine transform is reduced to two integer
  increments per row (Q16 fixed point: `position >> 16` is the source index,
  `(position >> 8) & 0xFF` the bilinear weight). For each row the x-range is
  intersected with the source parallelogram, so pixels outside the shape are
  never sampled. The remaining float work (`cos`/`sin`, corner projection, row
  bounds, `lround` of the row start) happens once per row; the inner loop is
  integer-only. Blending uses integer arithmetic; opaque targets use cached
  256-entry lookup tables per channel. There is no per-pixel floating-point
  division and no polygon clipping.
- **Two-stage compositing.** `setPixel()` already applies `transform.opacity`
  and composites into the source buffer with `sourceOver()`. `flush()` then
  blends the sampled result over the real target with `blendOverOpaque()` when
  the destination is opaque and `sourceOver()` otherwise. Overlapping
  primitives in one transformed draw are therefore blended in source space
  first, then the combined result is blended once over the window. Nesting
  adapters adds another full-size buffer and another resample pass.
- **Background reads.** `getPixel()` returns an already painted source pixel
  (for example a button body under its label) when its stored value is
  non-zero, and otherwise falls back to `transform.background`, which the
  constructor seeds from the target's `bgColor` when available. On the active
  path it always returns `true`, because primitives such as `OBJ::rounded()`
  and `OBJ::circle()` treat a `false` read as fatal. With an inactive transform
  it delegates to the target, so the target's own return value applies.
- **Alpha 0 is opaque here.** `setPixel()` promotes a source alpha byte of `0`
  to `255` before applying `opacity`, matching the library's `RGB_*`
  convention (see [Colors](#colors)).
- **Non-finite transforms are unsafe.** NaN/infinity in `rotation.z`,
  `scale.x/y` or `opacity` can reach `std::lround()` or a float-to-integer
  conversion in `flush()`/`setPixel()`, which is undefined behaviour. Keep
  transform fields finite.

`Frame::draw()` and `Button::draw()` create the adapter internally, so simply
animating their `rotation` / `scale` / `opacity` is enough. For raw shapes, use
`OBJ::draw(screen, shape, type)`.

### Example

```cpp
Pixel::OBJ::Shape shape;
shape.x = 40; shape.y = 40;
shape.width = 100; shape.height = 40;
shape.color = Color::RGBA_RED;

shape.rotation.z = 30.0f;   // 30 degrees around its centre
shape.scale.x = 1.5f;       // stretch horizontally
shape.opacity = 0.6f;       // 60 % alpha over the background

Pixel::OBJ::draw(window, shape, Pixel::OBJ::ShapeType::rectangle);
```

### Limitations of the current mapper

- The source buffer is as large as the target. Each active adapter acquires one
  full-size buffer (buffers are pooled and reused, so actual allocations are
  amortised) even if only a few pixels are touched; indexing stays trivial.
- Edge softness comes from the primitive's own antialiasing in source space;
  bilinear resampling smooths the result but does not add multisampling in
  destination space.
- Rotation does not change `Frame`/`Button` hit-testing; input still uses the
  untransformed `bounds`.
- Transforms are applied per draw call, not as a persistent layer. Drawing
  several shapes with the same transform means several adapter passes, each
  with its own resampling walk.
- Extremely small scale factors (near zero) are clamped internally to avoid
  dividing by zero.

---

## Render pipeline

`Window::render()` clears the software buffer, then every registered
`Drawable::draw()` writes into it. Drawing primitives write through
`Target::setPixel()`, so the same code works with `Window` and `_Screen::Screen_`.

```
Drawable::draw(Window&)
   ├─ [Transform active?] → TransformedTarget<Window>
   │                          └─ maps pixels + composites opacity
   ├─ OBJ::rectangle()   → setPixel()
   ├─ OBJ::circle()      → setPixel() / blendPixel()
   ├─ OBJ::rounded()     → fillPolygon() + line()
   └─ Text::draw()       → FreeType bitmap → blendPixel()
```

After all drawables have run, the buffer is uploaded with
`SDL_UpdateTexture(texture, nullptr, pixels.data(), width * 4)` and presented.

---

## Framebuffer backend

`_Screen::Screen_` in `src/IO/screen.hpp` is an alternative target:

```cpp
Pixel::Screen screen;
if (!screen.init()) return 1;

screen.clear(Color::RGBA_BLACK);
OBJ::rectangle(screen, shape);
Pixel::IO::render(screen);  // no-op today; see note
```

> **`Pixel::IO::render()` draws nothing in the current code.** `addPixel()`
> stores `{x, y, color}` into an `Object{x, y, width, height, color}`, so
> `width` becomes the colour and `height` stays `0`; the inner loop never runs.
> The `objects` vector is also a non-`inline` global in `render.hpp`, so
> including that header in two translation units produces a link error. Draw
> directly with `OBJ::rectangle()` / `OBJ::circle()` or fix `addPixel()` first.
> `OBJ::Help` has a working inline queue; see [Core namespaces](#core-namespaces).

`Init::FrameBuffer` opens `/dev/fb0`, reads `fb_var_screeninfo` and
`fb_fix_screeninfo`, validates dimensions and channel bitfields, and `mmap()`s
the device. `setPixel()` converts RGBA to the framebuffer's channel layout and
promotes alpha `0` to `0xFF`, like the `RGB_*` constants. `getPixel()` converts
back to `0xFFRRGGBB`: it hardcodes alpha to `0xFF` and ignores the framebuffer's
transparency field. Both honour `xoffset` / `yoffset`, but `clear()` does not —
it fills from the mmap origin instead of the visible area. The read/write path
assumes a little-endian CPU because it `memcpy()`s into an integer whose bit
positions match the reported field offsets; big-endian systems are not
supported. `src/IO/screen.hpp` includes `<linux/fb.h>` and opens `/dev/fb0`
unconditionally, so this backend is Linux-specific.

`::Help::isDISPLAY()` (global `Help` namespace from `include/help.hpp`) checks
`DISPLAY` / `WAYLAND_DISPLAY`, but it does not select a backend:
`Screen_::init()` always tries `/dev/fb0`.

---

## Performance notes

- `Window::clear()` is `O(width * height)` per frame.
- `OBJ::circle()` with `smooth = true` performs multi-sample coverage and is
  the most expensive primitive here. Consider `smooth = false` for large
  circles.
- Circle deformation is `O(360²)` per circle draw because of the neighbor
  influence loop. Reduce `circleInfluence` or avoid changing radii every frame.
- `OBJ::rounded()` generates `bodyCorner.size() * 13` polygon vertices before
  scanline filling.
- Animation updates are cheap: one `steady_clock` read and a few interpolations
  per property; finished animations are removed in the same frame.
- `Text` caches a single `FT_Library` per process. `FT_Set_Pixel_Sizes()` is
  only called when the effective pixel size actually changes; `draw()`,
  `getWidth()` and `getVerticalMetrics()` reuse the applied size. Direct
  assignment to `Text::size` is detected on the next call.
- An active transform adds a `TransformedTarget` pass: primitives render into
  a full-size source-space buffer, and `flush()` visits each destination pixel
  inside the transformed footprint once, bilinearly samples four source texels
  and composites them. The inner loop is integer-only, so the per-draw cost is
  roughly proportional to the transformed footprint, not to the whole frame;
  the buffer acquisition is per draw call. Build with `-O3` (the default for
  CMake `Release` builds); an unoptimised build is about eight times slower.
  Still avoid transforming very large smooth circles every frame.

---

## Extending the library

### Adding a new animation property

1. Add an anonymous struct with `enabled`, `start`, and `end` to
   `Pixel::UI::Animation`.
2. Add the corresponding field(s) to the target objects if they do not exist.
3. Handle it in `AnimationExecution<T>::apply()` inside each relevant
   `if constexpr` branch.
4. Use the helpers from `AnimationInternal` for conversion and clamping.
5. Document it in the property table above and add it to `example/main.cpp`.

### Adding a new animation target

1. Derive the type from `Pixel::LifetimeToken`.
2. Add a specialization:

   ```cpp
   template<> struct Pixel::UI::IsAnimationTarget<MyType> : std::true_type {};
   ```

3. Add an `else if constexpr (std::is_same_v<T, MyType>)` branch in
   `AnimationExecution<T>::apply()`.
4. Make sure all written fields exist on `MyType`.
5. Use `run << myObject << animation;` as usual.

### Adding a rendering primitive

Primitives are templates over the "screen" type and only require
`setPixel()` / `getPixel()` and an `initialized` member. Keep them in
`obj.hpp` or `obj2.hpp`, return `bool`, and avoid owning resources.

To make a primitive respect transforms, do **not** inspect `Shape::rotation`
directly. Instead route the call through `TransformedTarget` (see
[`OBJ::draw()`](#shape)) or have the owning UI type wrap the target, as
`Frame::draw()` and `Button::draw()` do. The adapter handles the mapping and
opacity once for the whole draw call.

---

## Known limitations

- **`Pixel::IO::objects` is still not `inline`.** The functions `addPixel()`,
  `render()`, and `clear()` in `src/IO/render.hpp` are `inline`, but the
  namespace-scope `std::vector<OBJ::Object> objects;` still has external
  linkage. This is fine for the current single-TU executable, but including
  `render.hpp` from several `.cpp` files will cause a multiple-definition
  error. Mark the variable `inline` before splitting the project. Its
  `addPixel()` also fills the wrong fields, so `Pixel::IO::render()` draws
  nothing today; see [Framebuffer backend](#framebuffer-backend).
- **`src/obj/obj2.hpp` has no include guard.** Including it twice in one
  translation unit fails with redefinition errors. Prefer `pixel.hpp` or add
  `#pragma once`.
- **`Button` is non-copyable.** Return it by reference from factory helpers,
  or use `clone()` when a copy is needed. It is still implicitly movable, but
  moving a registered or animated button is unsafe.
- **Moving an animated object is unsafe.** `LifetimeToken`'s move transfers the
  token, so the animation does not expire but keeps writing to the old address.
  A `const` animation target, on the other hand, passes `IsAnimationTargetV`
  and then fails to compile at the first field write.
- **`Frame` content is non-owning.** `content.text`, `content.button`, and
  `content.shape` must outlive the frame. The lifetime token covers animations,
  not these content pointers. `Frame::drawContent()` also never renders
  `content.button`, and draws text before the shape.
- **Some animatable fields have no visual effect.** `Frame::cornerRadius` is
  written but not used by `Frame::draw()`, and `Button`'s `color` animation
  only changes `style.color`, not the label's `text.color`.
- **Alpha `0` is inconsistent across paths.** `RGB_*` constants are
  `0x00RRGGBB`; text skips them, while transform/screen paths treat them as
  opaque. Smooth circle/rounded blending also ignores source alpha. Use
  `RGBA_*` values; see [Colors](#colors).
- **Window lifecycle is limited.** `close()` calls the process-global
  `SDL_Quit()`, `Window` is copyable despite owning raw SDL handles,
  `create()` has no software fallback and leaks a partially created window on
  failure, and there is no `removeObject()`.
- **Fixed-size circle control array.** `Shape::corner` has exactly 360 entries.
- **Framebuffer backend is Linux-specific** and needs access to `/dev/fb0`.
  `clear()` ignores `xoffset`/`yoffset`, `getPixel()` hardcodes alpha `0xFF`,
  and the read path assumes little-endian; see
  [Framebuffer backend](#framebuffer-backend).
- **`Window::width`/`height` are `const`.** Resizing the SDL window does not
  resize the pixel buffer, and mouse coordinates no longer map to pixels after
  a resize.

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `Pixel::std::...` compiler errors | A `namespace Pixel {` was left unclosed in a header; check brace balance. |
| `invalid use of incomplete type 'Frame'` | `run.hpp` must be included after `frame.hpp`/`pixel.hpp`; do not include `animation.hpp` alone when calling `apply()`. |
| `undefined reference to ...updateAnimations` | Stale design: use `Run` / `Animatable` instead of a free helper function; do a clean rebuild. |
| `use of deleted function Button::Button(const Button&)` | Do not return `Button` by value; return `Button&` or use `clone()`. |
| `ISO C++ forbids converting a string constant to char*` | Use `std::string name` / `setName()`; do not assign literals to `char*`. |
| `static assertion failed: Pixel::UI::Run supports only ...` | The animated type is not `Frame`, `Button`, or `OBJ::Shape`. |
| `const Frame` passes the assertion but fails on assignment | `IsAnimationTargetV` strips const; animate a non-const object. |
| `multiple definition of enum class Pixel::OBJ::ShapeType` | `obj2.hpp` was included twice; include `pixel.hpp` or add `#pragma once` to `obj2.hpp`. |
| `multiple definition of Pixel::IO::objects` | `render.hpp` was included from several `.cpp` files; mark the vector `inline` or keep a single TU. |
| Animation disappears immediately | `duration` is `0`, `finished()` became true, or the target's lifetime token expired. |
| Animation keeps running after a move | Moving transfers the token but not the animation's stored pointer; keep animated objects stationary. |
| Nothing moves | The property's `enabled` flag is `false`, or `window.update()` is not called in the loop. |
| Rotation/scale/opacity have no effect | The shape was drawn with `rectangle()` / `circle()` / `rounded()` directly; use `OBJ::draw()` or a `Frame`/`Button`. Also check that `rotation.z` (not `x`/`y`) is set. |
| Rotated button responds in the wrong place | Hit-testing uses the untransformed `bounds`. After an SDL resize, pixels also keep the old size. |
| Text is invisible or a button body looks black | `RGB_*` constants have alpha `0`; use `RGBA_*` values. |
| Rounded frame shape does not appear | Fill `content.shape->bodyCorner` with absolute corner coordinates; `Frame::update()` does not do it. |
| `SDL_CreateRenderer()` fails on a headless machine | `create()` requests only an accelerated renderer; try `SDL_RENDER_DRIVER=software` or add a software fallback. |
| Crash after closing one of two windows | `close()` calls process-global `SDL_Quit()`; keep one window per process for now. |
| Fonts do not render | Bundled file was not found; check `fonts/`, `PIXEL_FONT_DIR` or `PIXEL_FONTS_DIR`. A direct path/family still works: `text.setFont("/path/to/font.ttf")`. |
| Framebuffer init fails | No `/dev/fb0` permissions; check user group or run from a TTY. |
| Framebuffer `clear()` fills the wrong area | `clear()` ignores `xoffset`/`yoffset`, unlike `setPixel()`/`getPixel()`. |

---

## Project layout

```text
Pixel/
├── CMakeLists.txt
├── README.md
├── include/
│   ├── pixel.hpp        public umbrella header
│   ├── color.hpp        RGB/RGBA constants
│   └── help.hpp         common includes and isDISPLAY()
├── fonts/
│   ├── Inter-Regular.ttf          default UI font
│   ├── JetBrainsMono-Regular.ttf  monospace preset
│   ├── DejaVuSans.ttf             fallback / Sans preset
│   ├── DejaVuSansMono.ttf         Mono preset
│   ├── DejaVuSerif.ttf            Serif preset
│   └── LICENSE-*.txt              font licenses
├── src/
│   ├── lifetime.hpp     LifetimeToken
│   ├── transform.hpp    Rotation / Scale / Transform
│   ├── transformed.hpp  TransformedTarget render adapter
│   ├── IO/
│   │   ├── screen.hpp   framebuffer backend
│   │   └── render.hpp   Pixel::IO helpers
│   ├── obj/
│   │   ├── obj.hpp      Shape, rectangle, line, circle
│   │   ├── obj2.hpp     rounded shapes
│   │   └── text.hpp     FreeType text
│   └── UI/
│       ├── window.hpp   Window, Drawable, Animatable
│       ├── button.hpp   Button
│       ├── frame.hpp    Frame
│       ├── animation.hpp Animation data
│       └── run.hpp      interpolation and execution
├── example/
│   └── main.cpp         full demo of Frame/Button/Shape animations
├── shell/
│   └── shell.hpp        empty stub (`// ...`), not used by the build
└── .vscode/
    ├── tasks.json
    └── c_cpp_properties.json
```
