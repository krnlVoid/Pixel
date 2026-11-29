# Pixel

**Pixel** is a small, header-only C++20 library for software-rendered 2D graphics,
a lightweight UI layer, and a data-driven animation system.

It renders into an in-memory pixel buffer and presents that buffer either through
**SDL2** (desktop window) or directly into a Linux **framebuffer** (`/dev/fb0`).
Text is provided through **FreeType** and **Fontconfig**, including UTF-8, kerning,
and coverage-based blending. A header-only **shell** layer adds mixed PowerShell,
Bash and C-style syntax, `&&`/`||` command chains, command history and real system
commands on top of both targets. `Pixel::IO` decodes terminal bytes into logical
input events and `Shell::ShellView` turns those events into edits and history
recall; see [Shell](#shell).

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
15. [Shell](#shell)
    - [Header-only main.cpp](#header-only-maincpp)
    - [Entry points and lifecycle](#entry-points-and-lifecycle)
    - [Help and system commands](#help-and-system-commands)
    - [Mixed syntax](#mixed-syntax)
    - [Command chains and short-circuiting](#command-chains-and-short-circuiting)
    - [History and keys](#history-and-keys)
    - [Input events from Pixel::IO](#input-events-from-pixelio)
    - [UI::Button integration](#uibutton-integration)
    - [Pixel::IO text layer](#pixelio-text-layer)
    - [View and session API](#view-and-session-api)
    - [Rendering model](#rendering-model)
    - [Measured shell cost](#measured-shell-cost)
16. [Performance and system internals](#performance-and-system-internals)
17. [Extending the library](#extending-the-library)
18. [Known limitations](#known-limitations)
19. [Troubleshooting](#troubleshooting)
20. [Project layout](#project-layout)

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

- `CMake: Configure` — runs `sh cmake-configure.sh`. That script clears the
  build directory with `--fresh`, selects Ninja if available (otherwise
  `make`), passes the detected program as `CMAKE_MAKE_PROGRAM`, and enables
  `PIXEL_BUILD_BENCHMARKS`. This avoids the
  `no such file or directory: /usr/bin/gmake` failure when the environment has
  no `gmake` symlink, without fragile nested shell quoting in `tasks.json`.
- `CMake: Build` — configures first, then builds all targets
- `C/C++: g++ build active file` — a generated VS Code task; **do not use it for
  project sources**. It has no `-std=c++20`, no `-Iinclude -Isrc` and no
  SDL2/FreeType/Fontconfig flags, so it cannot compile any file of this repo.

If no build type is selected, `CMakeLists.txt` defaults to `Release`. Measured
against the same machine, `-O0` makes the 45°/1.5× transform **6.54×** slower
and the smooth filled circle **6.24×** slower; see
[Unoptimised build](#unoptimised-build). Pass `-DCMAKE_BUILD_TYPE=Debug`
explicitly if you need debug symbols.

Because the project is header-only, a direct dynamic compile also works:

```bash
g++ -O3 -std=c++20 example/main.cpp \
    -Iinclude -Isrc \
    $(pkg-config --cflags --libs sdl2 freetype2 fontconfig) \
    -o Pixel
```

`benchmark/bench.hpp` includes `<color.hpp>` explicitly. Older GCC versions
happened to get `Color::RGBA_BLACK` transitively; GCC 16.2.0 (the compiler in
the VS Code Flatpak toolchain) does not, so the include is required. The same
`-Iinclude` path that makes `pixel.hpp` work makes `<color.hpp>` work; see
[Troubleshooting](#troubleshooting).

CMake builds one single-translation-unit executable: `Pixel` from
`example/main.cpp` (the animation demo). The shell needs **no `shell.cpp`**:
include `pixel.hpp` in your own `main.cpp` and call the entry point directly.

```cpp
#include <pixel.hpp>

int main() {
    return Pixel::Shell::sh() ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

Use `Pixel::Shell::_sh()` instead when you always want the framebuffer/TTY
entry point. See [Known limitations](#known-limitations) before splitting
the library into several `.cpp` files.

The reproducible benchmarks from
[Performance and system internals](#performance-and-system-internals) are
optional CMake targets:

```bash
sh cmake-configure.sh
cmake --build build -j
./build/pixel_primitives_bench
./build/pixel_text_bench
./build/pixel_window_bench
./build/pixel_frame_bench
./build/pixel_window_regression
./build/pixel_shell_bench
./build/pixel_shell_test
```

They use the same default `Release` flags as `Pixel`. `cmake-configure.sh`
chooses Ninja or make and passes `--fresh`; with CMake older than 3.24, delete
`build/` first.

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
| `src/IO/text.hpp` | `Pixel::IO` text I/O: lines, quoting, raw stdin, scroll helpers, `TextInput` / `TextOutput`, TTY render | `<termios.h>`, `<unistd.h>` |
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
| `Pixel::UI` | `Window`, `Drawable`, `Animatable`, `Frame`, `Button`, `Animation`, `Run`, `ShellView` alias |
| `Pixel::OBJ` | `Shape`, `Object`, `Text`, `ShapeType`, `rectangle()`, `line()`, `circle()`, `rounded()`, `draw()` |
| `Pixel::OBJ::Help` | `objects`, `render()`, `fillPolygon()` — a second, working object queue |
| `Pixel::IO` | `objects`, `addPixel()`, `render()`, `clear()`, `RawTerminal`, `readByte()`, `readLine()`, `KeyCode`, `InputEvent`, `InputDecoder`, `readInput()`, `TextInput`, `TextOutput`, `splitLines()`, `joinLines()`, `quoteArgument()`, scroll helpers, TTY render — I/O only |
| `Pixel::Shell` | `Session`, `Value`, `sh()`, `_sh()`, `shellScreen()`, `Help`, `ShellView`, `ShellPalette`, theme/blink helpers; alias `Pixel::shell` |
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

1. `SDL_PollEvent()` — handles `SDL_QUIT`, mouse motion and left button state;
   every polled event is also offered to `Drawable::onEvent()`.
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

bool addObject(Drawable* object);    // deduplicates by pointer
bool removeObject(Drawable* object); // unregisters by pointer
```

`setPixel()` treats out-of-bounds coordinates as a successful no-op;
`getPixel()` returns `false` for out-of-bounds coordinates. Both require
`initialized == true`, i.e. `init()` must have succeeded first.

`addObject()` and `removeObject()` only manage a `Drawable*`; ownership stays
with the caller. A `Frame` or `Button` destroyed before its `Window` still
leaves a dangling pointer behind, and the next `update()`/`render()` calls into
freed memory. Unregister it first or keep every registered drawable alive for
at least as long as the window. `removeObject()` returns `false` when the
pointer was not registered.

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
    virtual void onEvent(const SDL_Event&) {}
    virtual ~Drawable() = default;
};
```

`onEvent()` is optional and defaults to a no-op, so existing drawables are
unaffected. `Pixel::Shell::ShellView` uses it for SDL text input and key presses.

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

`Window::render()` runs in this order:

1. `clear()` erases the rectangle covered by the **previous** frame and pushes
   it into `uploads_`.
2. Every registered `Drawable::draw()` writes into the buffer. `setPixel()`
   records the new pixels in `drawn_` and `newUpload_` only when the colour
   actually changes.
3. `newUpload_` is pushed into `uploads_` as its own rectangle.
4. One `SDL_UpdateTexture()` call is issued per rectangle in `uploads_`, then
   the texture is copied to the renderer and presented. `uploads_` and
   `newUpload_` are cleared; `drawn_` survives until the next `clear()`.

The erased old area and the newly drawn area are kept as **separate**
rectangles. The space between two positions of a moving object is therefore
never uploaded. The first frame and every `bgColor` change use one full-frame
rectangle because the texture contents are unknown at that point. Writing
directly to the public `Window::pixels` vector bypasses this tracking and will
not produce an upload.

```
clear(drawn_) → uploads_ += old rect; drawn_.reset()
Drawable::draw(Window&)
   ├─ [Transform active?] → TransformedTarget<Window>
   │                          └─ maps pixels + composites opacity
   ├─ OBJ::rectangle()   → setPixel()
   ├─ OBJ::circle()      → setPixel() / blendPixel()
   ├─ OBJ::rounded()     → fillPolygon() + line()
   └─ Text::draw()       → cached FreeType mask → blendPixel()
uploads_ += newUpload_
SDL_UpdateTexture() once per rect → SDL_RenderCopy() → SDL_RenderPresent()
```

Drawing primitives write through `Target::setPixel()`, so the same code works
with `Window` and `_Screen::Screen_`. The example loop paces this work to
60 frames/s with `SDL_GetTicks()`/`SDL_Delay()`; VSync is deliberately not
requested because its behaviour is driver-dependent.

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

## Shell

`shell/` is a header-only interactive shell subsystem. It runs **real system
commands** through `/bin/sh -c`, translates common PowerShell cmdlets to POSIX
tools, and keeps C-style variables, expressions and `if () {}` blocks on top.
There is no `shell.cpp` and no `PixelShell` target: include `pixel.hpp` in your
own `main.cpp` and call `Pixel::Shell::sh()` or `Pixel::Shell::_sh()`.

Commands are not sandboxed. They can read, write and delete real files, and
redirection, globs and command substitution are handled by the real shell. Read
`help security` before running untrusted input.

The presentation is structured: `PIXEL SHELL` stays at the top left, only the
`settings` button sits at the top right, and the current `pwd` stays in the
prompt at the bottom left. There is no top-right `pwd` and no sun indicator.
Output lines are colour-coded, the prompt stays pinned at the bottom, and the `_` cursor blinks
through `Pixel::Animation`. The `settings` button opens an in-buffer overlay
with theme, font-size and blink-speed options; no second SDL window or platform
widget is created. Scrollback is handled by `Pixel::IO` and works with the
mouse wheel, PageUp/PageDown, Home and End.

### Header-only main.cpp

Desktop or framebuffer, chosen automatically from `DISPLAY` /
`WAYLAND_DISPLAY`:

```cpp
#include <pixel.hpp>

int main() {
    return Pixel::Shell::sh() ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

Always use the framebuffer/TTY entry point:

```cpp
#include <pixel.hpp>

int main() {
    return Pixel::Shell::_sh() ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

Both calls own their complete input/render loop and return only after `exit`,
EOF, Ctrl-C or window close. Do not wrap them in another `while` loop.

### Entry points and lifecycle

```cpp
Pixel::UI::Window window(800, 500);
Pixel::Shell::sh(window);          // desktop shell, owns the SDL loop
```

```cpp
Pixel::Screen screen;
Pixel::Shell::_sh(screen);         // framebuffer/TTY shell
Pixel::shell::_sh(screen);         // lowercase alias, same function
Pixel::Shell::_sh();               // no-argument framebuffer/TTY shell
```

| Function | Target | Return | Owns the loop? |
|---|---|---|---|
| `Pixel::Shell::sh(window)` | SDL `Window` | `true` when the shell session ended normally | Yes |
| `Pixel::Shell::_sh(screen)` / `Pixel::shell::_sh(screen)` | framebuffer `Screen_` | `false` only if `screen.init()` fails | Yes |
| `Pixel::Shell::_sh()` / `Pixel::shell::_sh()` | singleton `Screen_` | same as above | Yes |
| `Pixel::Shell::sh()` | auto | desktop when a display exists, otherwise `_sh()` | Yes |
| `Pixel::Shell::shellScreen()` | singleton `Screen_` | reference | No |

`sh(window)` starts SDL text input, registers a `Pixel::Shell::ShellView` as a
`Drawable`, runs `window.update()` / `window.render()` at 60 fps with
`SDL_Delay()`, and removes the view on exit. The no-argument `sh()` creates its
own **900×490** window. `_sh(screen)` initialises the framebuffer, enables raw
stdin when stdin is a TTY, renders into `screen`, and restores the terminal on
return.

For a custom frame loop, keep the pieces separate:

```cpp
Pixel::UI::Window window(800, 500);
if (!window.create())
    return EXIT_FAILURE;

Pixel::Shell::Session session;
Pixel::Shell::ShellView view(session);

window.addObject(&view);   // SDL events become Pixel::IO::InputEvents in onEvent()
view.startInput();         // safe: no-op until SDL video is initialised

while (window.running && !session.done) {
    window.update();
    window.render();
    SDL_Delay(16);
}

view.stopInput();
window.removeObject(&view);
```

`ShellView` must outlive its registration in `window.objects`. Skipping
`window.addObject(&view)` is the main reason keys, Up/Down history and button
clicks appear to be missing in an embedded loop: `Window::update()` is the only
place that forwards `SDL_PollEvent()` events to `Drawable::onEvent()`. Inside
`ShellView::onEvent()`, SDL keys are converted to `Pixel::IO::InputEvent` and
handled by `ShellView::onInput()` — the same method the TTY decoder calls.
`startInput()` and `stopInput()` are no-ops when `SDL_Init(SDL_INIT_VIDEO)` has
not been called, so they are safe in script/TTY code. `Window::update()` calls
`ShellView::update()`, which advances the `Pixel::UI::Animation` cursor and all
`Pixel::UI::Button` hover/click states; the TTY entry point calls
`ShellView::tick()` for the cursor.

While scrolled up, new output does not move the viewport; submitting a command
from the newest position keeps it pinned to the bottom. The session `pwd` is in
the bottom-left prompt only; there is no `pwd` in the header.

### Help and system commands

The help system lives in its own `shell/help.hpp` and is available inside the
shell:

```text
help                 index of all topics
help all             complete manual
help security        sandbox warning and safe usage
help commands        every builtin and alias
help powershell      cmdlet / parameter translations
help search process  search all topics
help Get-ChildItem   jump to the topic for one command
```

Inside the shell: mouse wheel or PageUp/PageDown scrolls the `Pixel::IO`
scrollback, Home/End jumps to the oldest/newest lines, Up/Down recalls command
history, Ctrl-S toggles the settings overlay, and Ctrl-C exits. `help syntax`
documents chains, `help ui` documents the embedded view, and `help io` lists the
scroll helpers.

Topics: `start`, `syntax`, `bash`, `powershell`, `files`, `text`, `processes`,
`system`, `network`, `git`, `scripts`, `io`, `ui`, `security`, `examples`,
`commands`, `troubleshooting`.

Non-builtin commands are executed as `/bin/sh -c '<command source>'` with the
session working directory and exported variables. Real commands therefore work
as expected:

```text
pwd
ls -la | grep src
echo "hello world" > greeting.txt
cat greeting.txt | grep -i world
find . -name '*.cpp' | xargs wc -l
ps -ef | head -n 20
curl -I https://example.com
```

Builtins: `echo` / `Write-Output` / `Write-Host`, `cd` / `Set-Location`, `pwd`
/ `Get-Location`, `clear` / `cls` / `Clear-Host`, `help` / `Get-Help` / `man`,
`set`, `exit` / `quit`, and the boolean helpers `true` / `false`. `cd` only
changes `Session::workingDirectory`; the embedding process keeps its own
directory, while every child is started with `chdir()`. `true` and `false`
return their status without spawning a process, which makes chains such as
`false || help` deterministic and cheap.

PowerShell aliases are translated to real POSIX tools:

| PowerShell | POSIX |
|---|---|
| `Get-ChildItem`, `dir` | `ls -la` |
| `Get-Content`, `type` | `cat`, `tail -n`, `head -n` |
| `New-Item` | `mkdir -p` or `touch` |
| `Remove-Item` | `rm -r` |
| `Copy-Item`, `Move-Item` | `cp -r`, `mv` |
| `Get-Process` | `ps -eo pid,comm,pcpu` |
| `Stop-Process` | `kill`, `pkill` |
| `Select-String` | `grep -i` |
| `Sort-Object`, `Measure-Object` | `sort`, `wc` |
| `Get-Date`, `Get-Command` | `date`, `command -v` |
| `Test-Path` | `test -e` plus `True` / `False` output |

Parameters such as `-Path`, `-Name`, `-Pattern`, `-ItemType`, `-Id`, `-First`,
`-Last`, `-Tail`, `-Head`, `-Destination`, `-Force`, `-Recurse` and
`-CaseSensitive` are translated where meaningful. PowerShell object pipelines
and scriptblocks are not interpreted; `Where-Object` maps to text `grep`.

Security model: `/bin/sh -c`, no sandbox, no allow list. stderr is merged into
stdout so errors appear in the scrollback. Only run trusted input.

### Mixed syntax

| File | Responsibility |
|---|---|
| `shell_lexer.hpp` | tokens, strings, word-start comments, PowerShell names, operators, source offsets; `&&` and `||` are single operators |
| `shell_parser.hpp` | `Word` offsets / quoted flags, assignments, pipelines, `if () {}`, `else`, multi-line blocks, and `&&`/`||` chain statements |
| `shell_interpreter.hpp` | values, expressions, builtins, short-circuit chain execution, `/bin/sh -c` execution, aliases, environment, history |
| `help.hpp` | topic help, command reference and full-text search |
| `shell_view.hpp` | `Pixel::Shell::ShellView` with pooled `OBJ::Text` lines, scroll offset, themed chrome, `InputEvent`/SDL bridge, settings button and `Pixel::Animation` cursor |
| `shell.hpp` | `sh()` / `_sh()` entry points, TTY helpers and the `Pixel::shell` alias |

Examples that work today:

```text
ls -la | grep src
Get-Process | grep -i pixel
$speed = 60
if ($speed >= 60 && $speed < 120) { echo "fast" } else { echo "slow" }
$total = (2 + 3) * 4
set name=Pixel
echo $name
cls && help
false || help
false && echo BAD || echo GOOD
echo ready > status.txt
cat missing.txt 2>&1
help all
exit
```

Variables are case sensitive; a leading `$` is stripped for storage and Pixel
variables are exported to child commands. Expression operators are `+ - * /`,
`== != < <= > >=`, `&& || !` and parentheses. Redirection (`>`, `>>`, `<`),
command substitution (`$(...)`, backticks), `;` and globs stay in the original
command source and are handled by `/bin/sh`. A failed command adds
`error: command exited with status N` instead of ending the session; that
status drives `&&` and `||`. See the next section for chain grammar and
short-circuit rules.

### Command chains and short-circuiting

`&&` and `||` are **not** delegated to `/bin/sh` any more. The lexer emits them
as single `Symbol` tokens, and the parser builds a `Statement::Kind::Chain` AST
node. This matters because builtins, assignments and `if` blocks can be chained
just like real commands.

```text
orChain       := andChain ( '||' andChain )*
andChain      := primary ( '&&' primary )*
primary       := assignment | ifBlock | pipeline
```

`&&` binds tighter than `||`; both are left-associative. Execution uses the
`success` flag of `ExecutionResult`:

| Chain | Right side runs when |
|---|---|
| `left && right` | `left.success == true` |
| `left || right` | `left.success == false` |

Examples:

```text
cls && help                   help runs after cls succeeded
false || help                 help runs because false failed
false && echo BAD || echo GOOD   GOOD runs, BAD does not
echo one && echo two          both builtins run in one submission
help && cls                   help output is cleared by cls
```

The last case is handled by `ExecutionResult::clearOutput`: `cls` clears both
the already printed scrollback and output that earlier chain links queued in
the same submission. `exit` also stops a chain immediately.

The parser treats top-level chain operators as statement separators. Inside
parentheses they remain boolean expression operators:

```text
$a = ($b && $c)     boolean expression stored in $a
$a = 1 && echo ok   assignment, then a chain to echo
if ($a) { echo yes } && echo done   if block, then a chain
```

Because `&&` / `||` are parsed before a command is handed to `/bin/sh`, a
command such as `echo ready > status.txt && cat status.txt` becomes two command
sources: `echo ready > status.txt` and `cat status.txt`. Quoted text keeps its
literal operators: `echo "a && b"` prints `a && b`.

`true` and `false` are builtins with no output, so they can be used as cheap,
deterministic chain operands. A real failing command still contributes its
`error: command exited with status N` line to the scrollback.

### History and keys

Every non-empty submitted line is appended to `Session::history` and
`historyPosition` is set to its end. `Session::historyBack()` and
`Session::historyForward()` move that cursor and replace `Session::input`;
forward past the newest entry clears the input line.

| Input | Action |
|---|---|
| `Up` / `Down` | walk history from newest to oldest and back; the recalled line replaces `Session::input` |
| `Esc` | clear the current input line |
| `Ctrl-C`, `Ctrl-D` | end the session (`Ctrl-D` only with empty input) |
| mouse wheel, PageUp/PageDown, Home/End | scrollback, not history |
| `Ctrl-S` | toggle settings; numbers `1`–`9`, `0` select settings options |

`ShellView::onEvent()` accepts both the logical keysym (`SDLK_UP`,
`SDLK_DOWN`) and the physical scancode (`SDL_SCANCODE_UP`,
`SDL_SCANCODE_DOWN`). The scancode fallback keeps Up/Down working even when a
keyboard layout produces an unexpected `keysym`. SDL keys are converted into
`Pixel::IO::InputEvent` values and then sent to `ShellView::onInput()`.

In the TTY/framebuffer backend, `Pixel::IO::InputDecoder` recognises the raw
terminal sequences `ESC [ A` / `ESC O A` and `ESC [ B` / `ESC O B` and reports
`KeyCode::Up` / `KeyCode::Down`. `_sh()` passes those events to the same
`ShellView::onInput()` method. Both paths call `Session::historyBack()` /
`historyForward()`, which assign the recalled command directly to
`Session::input`. It is therefore visible in the prompt line immediately, and
pressing Enter submits that exact text. There are no clickable history buttons
any more — history is keyboard-only.

For embedded views, `window.addObject(&view)` is mandatory. Without it
`Window::update()` never calls `ShellView::onEvent()`, so typing, history keys
and every click are silently lost. A full custom loop is shown in
[Entry points and lifecycle](#entry-points-and-lifecycle).

### Input events from Pixel::IO

`src/IO/text.hpp` is now the single place where terminal bytes become logical
key events. `Pixel::IO` has no dependency on `Shell`, `ShellView` or
`Session::input`; it only produces an `InputEvent`. `Shell` receives that event
and decides what it means. This split is intentional: the same decoder can be
tested without a terminal and the same event handler can be called from SDL and
from a raw framebuffer TTY.

The public types are:

| Type / function | Meaning |
|---|---|
| `enum class Pixel::IO::KeyCode` | `Text`, `Up`, `Down`, `Left`, `Right`, `PageUp`, `PageDown`, `Home`, `End`, `Enter`, `Backspace`, `Escape`, `CtrlC`, `CtrlD`, `CtrlS`, `Unknown`, `None` |
| `struct Pixel::IO::InputEvent` | `key`, `text` (UTF-8 text for `Text`), `eof`, and the first raw byte in `raw` |
| `makeKeyEvent(key)` / `makeTextEvent(text)` / `makeEofEvent()` | small factories used by decoders and front ends |
| `InputDecoder` | stateful decoder; `next()` consumes one logical key event |
| `readInput()` | decode from real stdin with the default `InputDecoder` |
| `readInput(reader, ready)` / `readInput(reader)` | decode from an injected byte source, used by tests |

Recognised byte sequences:

| Bytes | `KeyCode` |
|---|---|
| `ESC [ A`, `ESC O A` | `Up` |
| `ESC [ B`, `ESC O B` | `Down` |
| `ESC [ C`, `ESC O C` | `Right` |
| `ESC [ D`, `ESC O D` | `Left` |
| `ESC [ 5 ~`, `ESC O 5 ~` | `PageUp` |
| `ESC [ 6 ~`, `ESC O 6 ~` | `PageDown` |
| `ESC [ H`, `ESC [ 1 ~`, `ESC [ 7 ~` | `Home` |
| `ESC [ F`, `ESC [ 4 ~`, `ESC [ 8 ~` | `End` |
| `CR` or `LF` | `Enter` |
| `BS` (`0x08`) or `DEL` (`0x7F`) | `Backspace` |
| `0x03`, `0x04`, `0x13` | `CtrlC`, `CtrlD`, `CtrlS` |
| a lone `ESC` | `Escape` |
| printable ASCII or a complete UTF-8 sequence | `Text` |
| read returning less than zero | `eof = true` |

`ESC` sequences are not guaranteed to arrive in one `read()`. After the first
`ESC`, `InputDecoder` uses `poll()` with a short timeout before deciding that it
was a lone Escape key. The timeout also prevents a half-finished UTF-8 sequence
from blocking the shell forever. `RawTerminal` still owns raw-mode setup and
restores the terminal when the shell exits.

A test can inject bytes without opening a pseudo-terminal:

```cpp
std::size_t position = 0;
const std::string bytes = "\x1b[A"; // ESC [ A

Pixel::IO::InputDecoder decoder(
    [&]() -> int {
        return position < bytes.size()
            ? static_cast<unsigned char>(bytes[position++])
            : -1;
    },
    [&]() { return position < bytes.size(); }
);

const Pixel::IO::InputEvent event = decoder.next();
// event.key == Pixel::IO::KeyCode::Up
```

The shell side of the bridge is one method:

```cpp
void Pixel::Shell::ShellView::onInput(const Pixel::IO::InputEvent& event);
```

`Up` and `Down` call `historyBack()` / `historyForward()`, which in turn call
`Session::historyBack()` / `Session::historyForward()` and write the recalled
command into `Session::input`. `Text` calls `insertText()`, `Enter` calls
`submitLine()`, and the remaining keys update scrollback, the input line or the
session flags. `Window::update()` converts SDL keyboard/text events into the
same `InputEvent` type before calling `onInput()`, so there is only one history
implementation to debug.

### UI::Button integration

All shell controls are real `Pixel::UI::Button` objects. The shell does not
draw its own buttons and does not use SDL widgets. In `ensureButtons()` each
control gets:

- `rounded`, `smooth` and a small `cornerRadius`;
- `text.center = true`, JetBrainsMono and the active shell font size;
- `style.color`, `style.hoverColor` and `style.pressedColor` from the palette;
- an `action.onClick` lambda that calls `applyButton(id)`.

| Button | Visible | Action |
|---|---|---|
| `settings` | main view | opens the settings overlay |
| `x` | settings | closes the overlay |
| `Dark`, `Sunny`, `Ocean` | settings | selects a palette |
| `14`, `16`, `18`, `20` | settings | changes the font size |
| `Slow`, `Norm`, `Fast` | settings | changes the cursor blink duration |

`ShellView::update(Window&)` lays out the buttons and forwards the frame's
mouse state to each `UI::Button::update()`, so hover, pressed state and clicks
come from the UI layer. `drawButtons()` calls `Button::draw()` for a
`UI::Window` and `drawImpl(target)` for framebuffer/buffer targets. A fully
transparent `UI::Button` (`opacity = 0.0f`) covers the screen while settings are
open and closes the overlay when the click lands outside the panel. That is the
same Frame + transparent Button pattern used by the clickable `GOOD DAY` text
in `example/main.cpp`.

### Pixel::IO text layer

`src/IO/text.hpp` contains the shell's text input/output layer in namespace
`Pixel::IO`:

| API | Meaning |
|---|---|
| `lower`, `upper`, `trim`, `containsIgnoreCase` | small string helpers |
| `splitLines`, `joinLines` | process output ↔ scrollback lines |
| `quoteArgument` | POSIX single-quote escaping for translated arguments |
| `hasShellMetacharacters` | detects `> < & ;`, globs and `$( )` |
| `appendLine`, `visibleLines`, `printLines` | bounded scrollback helpers |
| `scrollLimit`, `clampScrollOffset` | compute and clamp the maximum scroll offset |
| `scrollBack`, `scrollForward`, `scrollToBottom`, `scrollToTop` | move a `std::size_t` offset through scrollback |
| `visibleLines(deque, count, offset)` | return the scrolled slice of a deque |
| `RawTerminal`, `readByte`, `readLine` | terminal input; raw mode restored by RAII |
| `KeyCode`, `InputEvent`, `makeKeyEvent`, `makeTextEvent`, `makeEofEvent` | logical keys/events produced by the input decoder |
| `InputDecoder`, `readInput`, `stdinByteReady` | byte-to-event decoding, optional injection, `poll()`-based sequence timeout |
| `TextInput`, `TextOutput` | editable line + history and bounded output deque with scroll offset |
| `IgnoreSigPipe` | temporary `SIGPIPE` suppression during child writes |
| `renderTTY(screen, view, background)` | clears and draws a framebuffer target |

`Pixel::IO` deliberately contains no shell UI or shell presentation types. It
is the shared I/O layer used by `OBJ`, `UI`, `Pixel` and `Shell`. The shell owns
its view, palette and drawing helpers in `shell/shell_view.hpp` and consumes
`Pixel::IO` for text/scrollback/terminal input events, `Pixel::UI` for
`Drawable` and `Animation`, and `OBJ` for `Text`/`Shape`. `Pixel::UI::ShellView`
is only a UI-facing alias of `Pixel::Shell::ShellView`.

### View and session API

`Session` is renderer-independent and can be used in tests or scripts:

| Member | Meaning |
|---|---|
| `submit(line, echo = true)` | tokenises, parses and executes one physical line; returns `Executed`, `NeedMore` or `Done` |
| `print(line)` / `error(message)` | appends a line / an `error: ...` line to the 200-line scrollback |
| `variables` | `std::unordered_map<std::string, Value>`; assignment strips a leading `$` |
| `input`, `pending` | current editable line and accumulated multi-line source |
| `continuing`, `done` | block awaiting `}` and session-exit flag |
| `workingDirectory`, `previousDirectory` | session directory used by `cd` and every spawned child |
| `output`, `visibleLines(n)` | bounded deque and its last `n` entries |
| `history`, `historyPosition`, `historyBack()`, `historyForward()` | command history, cursor and Up/Down recall into `input` |

`Pixel::Shell::ShellView` is the rendering-dependent piece:

| Member | Meaning |
|---|---|
| `ShellView(session, margin = 12)` | binds a view to external session state |
| `draw(window)` / `drawTo(target)` | draws scrollback and prompt into any target with `initialized`, `width`, `height`, `getPixel()` and `setPixel()` |
| `onEvent(const SDL_Event&)` | handles mouse/wheel, converts SDL text/key events to `Pixel::IO::InputEvent` and calls `onInput()`; Up/Down work by keysym **or** scancode |
| `onInput(const Pixel::IO::InputEvent&)` | single keyboard handler for SDL and TTY; writes history recalls into `Session::input` |
| `startInput()` / `stopInput()` | SDL text-input lifecycle; no-op without SDL video |
| `insertText()`, `backspace()`, `submitLine()` | programmatic equivalents of typing |
| `historyBack()`, `historyForward()` | programmatic history recall used by `onInput()` for Up/Down |
| `scrollOffset()`, `atBottom()` | current `Pixel::IO` scroll position |
| `scrollBack()`, `scrollForward()`, `scrollPageUp()`, `scrollPageDown()` | move through the 200-line scrollback |
| `scrollToTop()`, `scrollToBottom()` | jump to oldest/newest visible lines |
| `update(window)` / `tick()` | advance the cursor; `update()` also lays out and updates every `UI::Button` |
| `currentPath()`, `cursorColor()` | visible `pwd` and animated cursor colour |
| `toggleSettings()`, `settingsVisible()` | control the in-buffer settings overlay |
| `setFontSize()`, `setBlinkDuration()`, `palette()` | change presentation settings programmatically |
| `session()` | access to the bound `Session` |

Expression results use `Pixel::Shell::Value` with type `String`, `Number` or
`Boolean`, created with `stringValue()`, `numberValue()` or `booleanValue()` and
convertible through `str()` / `truthy()`. `SubmitResult` has exactly the values
`Executed`, `NeedMore` and `Done`.

### Rendering model

All shell state lives in `Session`, so the language can be used without a
renderer. `ShellView` converts a scrolled `Pixel::IO::visibleLines()` slice plus
the fixed prompt into `OBJ::Text` objects. Those objects are pooled because each
`OBJ::Text` owns a FreeType face and glyph/kerning caches; rebuilding them per
line would dominate the frame.

The frame is laid out in three bands: a coloured header keeps `PIXEL SHELL` on
the left and only the `settings` button on the right, a scrollable output
viewport has a left accent and colour-coded lines, and a prompt bar keeps the
`pwd` on the left plus the `_` cursor and input next to it. There is no top-right
`pwd` and no sun indicator. `Pixel::Animation` is an alias of
`Pixel::UI::Animation`. Header, dividers and prompt bar use
`Pixel::Shell::shellFillRect()`; the cursor is an `OBJ::Shape` whose colour is
animated by `Pixel::UI::AnimationExecution` through
`Pixel::Shell::makeCursorBlinkAnimation()`.

The `settings` button opens a panel drawn into the same target buffer. Its
theme, font-size and blink-speed controls are `UI::Button` objects too, laid out
over the panel. Their rounded corners, centred labels, hover brightening and
click detection all come from `UI::Button`; the shell only supplies bounds,
palette and `onClick` actions. A transparent catcher button handles clicks
outside the panel. There is no second window, no SDL widget and no new rendering
backend.

The TTY entry point enables raw stdin mode while it runs, calls `tick()` for
the cursor and restores the terminal in its destructor. Button state is updated
only in the desktop path through `ShellView::update(Window&)`.

### Measured shell cost

Same machine and flags as [Measurement setup](#measurement-setup); median of
five runs for CPU-only rows and three runs for process-spawning rows from
`pixel_shell_bench`:

| Operation | Median | Min | Max |
|---|---:|---:|---:|
| Tokenize one `if`-block | 0.5 µs | 0.5 µs | 0.5 µs |
| Tokenize + parse one `if`-block | 1.2 µs | 1.2 µs | 1.3 µs |
| Execute one `if`-block with builtins | 6.2 µs | 6.2 µs | 6.3 µs |
| Execute `help commands` | 7.1 µs | 6.8 µs | 7.5 µs |
| Execute real `/bin/echo bench` | 845.8 µs | 835.5 µs | 852.7 µs |
| Execute real `printf ... | grep` pipeline | 1484.1 µs | 1472.2 µs | 1485.1 µs |
| Draw shell view, 800×500, themed | 292.6 µs | 292.2 µs | 294.4 µs |

These are the values of one recorded run. Process-spawning rows and cached
draws vary slightly between runs; rerun `pixel_shell_bench` for current values.
The draw row includes the coloured header, dividers, prompt bar, 40 output
lines and the animated cursor, not just cached glyph blitting.

Reproduce and validate:

```bash
./build/pixel_shell_bench
./build/pixel_shell_test
```

`pixel_shell_test` creates a temporary directory and checks parser word/source
handling, real file IO, redirection, pipelines, PowerShell aliases, the large
help system, variables, multi-line blocks, `&&` / `||` chains and precedence,
`Pixel::IO` byte decoding (`ESC [ A/B`, `ESC O A/B`, page/home/end, Enter,
Backspace, Ctrl-C/S, UTF-8), injected decoder events reaching
`ShellView::onInput()` and writing history into `Session::input`, history recall
through real SDL `Window::update()` events, exit handling, the `Pixel::IO`
scroll helpers, `Pixel::Animation` cursor, SDL wheel/PageDown events, view
rendering, window registration and the no-argument plus screen entry-point
signatures.


---

## Performance and system internals

All numbers in this section are **measurements of the current tree**, not
estimates. The benchmark sources live in `benchmark/` and are built by the
optional `PIXEL_BUILD_BENCHMARKS` CMake targets, so every value can be
reproduced with the commands at the end of this section.

### Measurement setup

| Item | Value |
|---|---|
| Date | 2026-11-29 |
| CPU | Intel(R) Core(TM) i9-10900F @ 2.80 GHz, 10 cores / 20 threads |
| OS / arch | Linux, x86_64, little endian |
| Compiler | `/usr/bin/c++` = GCC 13.3.0 |
| CMake | 3.28.3, Ninja |
| Compile flags | `-O3 -DNDEBUG -std=c++20` |
| Libraries | SDL2 2.30.0, FreeType 26.1.20, Fontconfig 2.15.0 |
| Buffer | 800 × 600 ARGB8888 = **1,920,000 bytes** per target |

Each benchmark prints the median of 5 independent timing runs plus the minimum
and maximum of those runs. Warm-up runs (10 % of the repetitions) fill lazy
caches before timing. A checksum over every 997th pixel is added to a sink so
the compiler cannot remove the drawing work. The window and frame benchmarks
set `Window::initialized = true` but leave `texture == nullptr`: they measure
CPU drawing and dirty-rect bookkeeping, **not** SDL driver or GPU present time.
Text uses the bundled `Inter` font and a 20-codepoint UTF-8 string
(`Hällo Pixel -- UTF-8`).

### Measured results, Release (`-O3`)

All times are per operation; lower is better.

| Operation | Median | Range of the 5 runs | What is measured |
|---|---:|---:|---|
| `buffer clear 800x600` | 46.5 µs | 46.1–46.8 µs | `std::fill` of the whole 1,920,000-byte buffer |
| `rectangle 200x200 opaque` | 66.6 µs | 66.1–70.1 µs | clear + filled `OBJ::rectangle()` |
| `circle 100x100 smooth=false` | 301.7 µs | 300.9–303.5 µs | clear + hard 360-point polygon fill and outline |
| `circle 100x100 smooth=true filled` | 609.0 µs | 603.9–610.7 µs | clear + 4×4 supersampled coverage |
| `circle 100x100 smooth=true outline` | 340.1 µs | 338.1–340.8 µs | clear + edge-bucketed 4×4 outline |
| `transform rotate45 scale1.5` | 1375.8 µs | 1373.9–1379.4 µs | clear + transformed 200×200 rectangle |
| `transform opacity0.5` | 995.1 µs | 991.6–997.0 µs | clear + transformed 200×200 rectangle at 50 % opacity |
| `text first draw, size 18` | 345.2 µs | 341.6–396.4 µs | first draw with an empty glyph cache |
| `text cached draw, size 18` | 57.4 µs | 56.7–58.9 µs | repeated draw with cached masks/kerning |
| `text first draw, size 48` | 425.6 µs | 419.2–472.7 µs | first draw with an empty glyph cache |
| `text cached draw, size 48` | 99.5 µs | 98.2–100.0 µs | repeated draw with cached masks/kerning |
| `window clear 200x200 dirty` | 4.4 µs | 4.1–4.5 µs | erase old rect + build upload list, CPU only |
| `window clear full 800x600` | 50.5 µs | 50.2–51.9 µs | full-buffer erase + upload list, CPU only |
| `window move 1px (two rects)` | 0.1 µs | 0.1–0.2 µs | one old 1×1 rect and one new 1×1 rect |
| `example-like frame, CPU draw+upload-list` | **1923.4 µs** | 1912.0–1934.7 µs | three transformed draws + two texts + one smooth circle, no SDL present |


The full-frame benchmark uses fixed mid-animation values so it is
deterministic: a 22.5°/1.25×/0.85-opacity text frame, a 30°/1.3×/0.8-opacity
rounded smooth button with a label, and a 45°/1.5×/0.7-opacity smooth filled
circle. At 60 fps the frame budget is 16.667 ms; the measured CPU work is
**1.923 ms, i.e. 11.5 % of that budget**. The earlier value of 3.02 ms/frame
reported outside this harness is **1.097 ms (36.3 %) higher** than the current
CPU-side result. GPU presentation and SDL event handling are excluded from
both numbers.

### Why it behaves this way

#### Frame pacing

`example/main.cpp` measures each frame with `SDL_GetTicks()` and sleeps the
remainder of a 16 ms target with `SDL_Delay()`. VSync is not requested because
driver behaviour would make the result platform-dependent. Without this
pacing the loop would consume a full CPU core even with no visible change.

#### Dirty rectangles and uploads

`Window` keeps three pieces of state:

- `drawn_`: the bounding rectangle written by the last `draw()` pass. It must
  survive until the next `clear()`, otherwise a moving object leaves a trail.
- `newUpload_`: the rectangle written by the current frame.
- `uploads_`: a vector of rectangles to send to SDL. It receives the erased
  `drawn_` rectangle in `clear()` and `newUpload_` at the end of `render()`.

`setPixel()` first compares the old colour; unchanged pixels are neither
recorded nor uploaded. On a normal frame, clearing is `O(drawn_ area)`, not
`O(width * height)`, and the upload is one `SDL_UpdateTexture()` per rectangle.
The old and new areas are never merged into one large rectangle, so the space
between two positions is not transferred. A moving 1×1 pixel from `x=10` to
`x=500` produces exactly `x=10..10` and `x=500..500`, never `x=0..500`.
`pixel_window_regression` prints and asserts those exact coordinates plus the
absence of a trail. The first frame and every `bgColor` change use one
full-frame rectangle. Direct writes to `Window::pixels` bypass tracking.

#### Primitives

`OBJ::rectangle()` and `OBJ::line()` are integer rasterisers.
`OBJ::circle()` builds a 360-point polygon each draw. With `smooth = false`
the polygon is filled with `Help::fillPolygon()` and stroked by 360 line calls.
With `smooth = true`, 4×4 subsamples produce 0..16 coverage per pixel in one
pass. Filled smooth circles are the most expensive ordinary primitive
(609.0 µs at 100×100 here), so prefer `smooth = false` for large circles.

The smooth outline path buckets edges by scanline and restricts each edge to
the x-range it can reach, with a per-sample stamp preserving the original
"one hit per sample" rule. That is why the outline is cheaper (340.1 µs) than
the filled smooth circle in this benchmark. Circle deformation is `O(360²)`
only when at least one radius actually differs from its base radius; otherwise
it resets 360 radii in `O(360)`. Animating many `corner` points every frame
still triggers the quadratic neighbour loop.

`OBJ::rounded()` generates `bodyCorner.size() * 13` polygon vertices before
scanline filling; a four-corner button therefore creates 52 vertices.

#### Transforms and opacity

An active `Transform` routes the draw through `TransformedTarget<Target>`.
Primitives render into a pooled RGBA buffer the size of the target
(1,920,000 bytes at 800×600); `clearTouched()` resets only the pixels painted
by the previous use, so pooling does not re-clear or re-allocate the full
buffer every frame. `flush()` walks only the destination bounds of the touched
source rectangle, maps each destination pixel back through the inverse affine
transform, and bilinearly samples four source texels. Row bounds are computed
in float once per row; the inner loop is Q16 fixed-point integer work.
Compositing is integer source-over, with cached 256-entry blend tables for
opaque destinations.

Cost is therefore proportional to the **transformed footprint**, not to the
whole frame, but a large rotated/scaled shape still costs about 1 ms here.
Nesting adapters adds another full-size buffer and another resample pass. The
full-size source buffer is a deliberate trade-off: a smaller bounds-aware
buffer would require bounds hints at every draw call and risks clipping text
overflow or rotated edges. Keeping it full-size costs memory, not measured
runtime.

#### Text

One `FT_Library` is shared process-wide. `FT_Set_Pixel_Sizes()` runs only when
the effective size changes, including direct assignment to `Text::size`.
Rasterised 8-bit glyph masks and kerning pairs are cached per `Text` instance
and invalidated when the font path or size changes. A cold 20-codepoint draw
costs 345.2 µs (size 18) or 425.6 µs (size 48) because FreeType loads and
renders every glyph; the cached draw costs 57.4 µs and 99.5 µs, i.e. 6.01×
and 4.28× faster. Animating a text position or colour now reuses those masks.

#### Animation

`Run` owns `AnimationExecution<T>` objects and calls `update()` once per frame.
Each execution reads `std::chrono::steady_clock`, interpolates only enabled
properties, writes the target fields, and removes itself in the frame its
`finished()` becomes true. `LifetimeToken` lets an expired target invalidate
the animation instead of keeping it alive. This path is not separately
benchmarked; it is small compared with transform and smooth-circle work.

#### Framebuffer backend

`Screen_` converts RGBA to the framebuffer channel layout through 256-entry
lookup tables and caches the last packed colour; `getPixel()` uses reverse
tables. This removes four multiply/divide operations per pixel, but every
pixel is still written through `/dev/fb0` mmap and there is no dirty tracking
there. It remains slower than the SDL buffer path and is Linux-specific.

### Unoptimised build

With `-O0 -DNDEBUG -std=c++20` on the same machine, the primitive benchmark
gives these exact medians:

| Operation | `-O3` | `-O0` | Slowdown |
|---|---:|---:|---:|
| `buffer clear 800x600` | 46.5 µs | 976.2 µs | 21.0× |
| `circle 100x100 smooth=true filled` | 609.0 µs | 3787.6 µs | 6.22× |
| `circle 100x100 smooth=true outline` | 340.1 µs | 2053.2 µs | 6.04× |
| `transform rotate45 scale1.5` | 1375.8 µs | 9099.2 µs | 6.61× |
| `transform opacity0.5` | 995.1 µs | 6717.2 µs | 6.75× |

CMake defaults to `Release` when no build type is given; pass
`-DCMAKE_BUILD_TYPE=Debug` explicitly only when debug symbols are needed.

### Reproducing the numbers

```bash
sh cmake-configure.sh
cmake --build build -j
./build/pixel_primitives_bench
./build/pixel_text_bench
./build/pixel_window_bench
./build/pixel_frame_bench
./build/pixel_window_regression
./build/pixel_shell_bench
./build/pixel_shell_test
```

`--fresh` is available from CMake 3.24; with older versions remove `build/`
first. If CMake fails while testing the compiler because `/usr/bin/gmake`
does not exist in that shell, install `build-essential` or configure with
`-G Ninja`; see [Troubleshooting](#troubleshooting). Small differences between
runs are normal CPU frequency and scheduler noise; the printed min/max show
the observed spread.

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
  failure. `removeObject()` exists but does not transfer ownership.
- **Shell commands are not sandboxed.** Builtins are handled in-process, but
  every other command runs through `/bin/sh -c` with real filesystem and
  process access. PowerShell aliases are translations, not full object
  pipelines; scriptblocks and .NET types are unsupported; see [Shell](#shell).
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
| CMake says `no such file or directory` for `/usr/bin/gmake` during compiler test | The selected generator needs GNU Make, but `gmake` is missing/broken in that environment (e.g. a VS Code toolchain with GCC 16/CMake 4.4). Install `build-essential`, or configure with Ninja: `cmake -S . -B build -G Ninja`. Make sure the terminal running CMake has `/usr/bin` in `PATH`. |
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
| `_sh(screen)` or `_sh()` returns `false` immediately | No `/dev/fb0` or no permission. Use `pixel_shell_test` for headless validation, or call `Session::submit()` from a small `main.cpp`. |
| Shell has no visible prompt | The target was not initialized: call `window.create()` / `screen.init()` first, or use `sh()` / `_sh()`, which do it for you. |
| Typing or Up/Down does nothing in an embedded loop | The window must call `update()` and the view must be registered with `window.addObject(&view)`; `ShellView::onEvent()` is fed from `SDL_PollEvent()` there and turns SDL keys into `Pixel::IO::InputEvent` values for `onInput()`. Also call `view.startInput()` after `create()`. |
| A custom TTY loop prints `^[[A` instead of recalling a command | The loop still reads raw bytes itself. Use `Pixel::IO::InputDecoder` / `readInput()` and pass every `InputEvent` to `ShellView::onInput()`; `Up` then writes the recalled line into `Session::input`. |
| Scrolling or blinking does nothing | The view must be registered and the loop must call `window.update()`; TTY code must call `view.tick()`. Wheel and PageUp/PageDown only affect a registered `ShellView`. |
| `pwd` seems wrong or missing | The bottom-left prompt shows `Session::workingDirectory`; there is no header `pwd`. `cd` changes that session directory only, not the host process directory. |
| Terminal stays in raw mode after a crash | `Pixel::IO::RawTerminal` restores it on normal scope exit; a hard kill needs `reset` or `stty sane`. |
| Shell says `command not found` or exits with status N | The real tool is missing from `PATH` or returned non-zero. Check with `command -v <tool>`; error output is merged into the scrollback. |

---

## Project layout

```text
Pixel/
├── CMakeLists.txt
├── README.md
├── cmake-configure.sh     generator-safe configure task helper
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
│   │   ├── render.hpp   Pixel::IO object queue
│   │   └── text.hpp     Pixel::IO text I/O and scroll helpers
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
│                        (the shell is header-only in shell/)
├── benchmark/
│   ├── bench.hpp        shared timing harness and 800x600 buffer
│   ├── primitives_bench.cpp   rectangle/circle/transform measurements
│   ├── text_bench.cpp         cold and cached glyph-cache measurements
│   ├── window_bench.cpp       dirty-rect clear/upload measurements
│   ├── frame_bench.cpp        deterministic example-like CPU frame
│   ├── shell_bench.cpp        shell tokenize/parse/execute/draw measurements
│   ├── shell_test.cpp         real commands, help, lifecycle and API regression
│   └── window_regression.cpp  exact old/new upload rectangles + trail test
├── shell/
│   ├── shell_lexer.hpp        tokenizer with source offsets
│   ├── shell_parser.hpp       words, statements, pipelines, if/else
│   ├── shell_interpreter.hpp  values, expressions, real /bin/sh -c execution
│   ├── help.hpp               topic help, command reference, search
│   ├── shell_view.hpp         ShellView, UI::Button controls and blink animation
│   └── shell.hpp              no-argument sh()/_sh() entry points and alias
└── .vscode/
    ├── tasks.json
    └── c_cpp_properties.json
```
