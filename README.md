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
12. [Render pipeline](#render-pipeline)
13. [Framebuffer backend](#framebuffer-backend)
14. [Performance notes](#performance-notes)
15. [Extending the library](#extending-the-library)
16. [Known limitations](#known-limitations)
17. [Troubleshooting](#troubleshooting)
18. [Project layout](#project-layout)

---

## Requirements

| Dependency | Purpose | CMake detection |
|---|---|---|
| C++20 compiler | Concepts-free but uses `if constexpr`, inline variables | `CMAKE_CXX_STANDARD 20` |
| CMake ≥ 3.16 | Build driver | `cmake_minimum_required` |
| SDL2 | Window, renderer, streaming texture, events | `find_package(SDL2 REQUIRED)` |
| FreeType | Glyph loading and rasterization | `find_package(Freetype REQUIRED)` |
| Fontconfig | Resolving font families to font files | `pkg_check_modules(FONTCONFIG REQUIRED fontconfig)` |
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

The VS Code workspace provides two tasks:

- `CMake: Configure` — runs `cmake -S . -B build`
- `CMake: Build` — configures first, then builds the `Pixel` target

Because the project is header-only, a direct compile also works:

```bash
g++ -std=c++20 example/main.cpp \
    -Iinclude -Isrc \
    $(pkg-config --cflags --libs sdl2 freetype2 fontconfig) \
    -o Pixel
```

The executable target contains a single translation unit (`example/main.cpp`).
See [Known limitations](#known-limitations) before splitting it into several `.cpp`
files.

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

- **Header-only.** Everything is `inline` or defined inside a class, so no
  separate library artifact is produced.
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
| `include/help.hpp` | `Help::isDISPLAY()` and common system includes | `color.hpp` |
| `src/lifetime.hpp` | `Pixel::LifetimeToken` | `<memory>` |
| `src/transform.hpp` | `Pixel::Rotation`, `Pixel::Scale` | — |
| `src/obj/obj.hpp` | `Object`, `Shape`, rectangle/line/circle helpers, circle deformation | `screen.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/obj/obj2.hpp` | `rounded()` polygon generation | `obj.hpp` |
| `src/obj/text.hpp` | `OBJ::Text`, FreeType runtime, Fontconfig lookup | `obj2.hpp` |
| `src/IO/screen.hpp` | `_Screen::Screen_`, framebuffer mmap backend | `help.hpp` |
| `src/IO/render.hpp` | `Pixel::IO` object list and `render()` | `screen.hpp`, `text.hpp` |
| `src/UI/window.hpp` | `Animatable`, `Drawable`, `Window` | SDL2, `help.hpp` |
| `src/UI/button.hpp` | `UI::Button` | `window.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/UI/frame.hpp` | `UI::Frame` | `button.hpp`, `obj.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp` |
| `src/UI/animation.hpp` | `UI::Animation` — data only | `color.hpp` |
| `src/UI/run.hpp` | Interpolation, `AnimationExecution`, `RunTarget`, `Run` | `animation.hpp`, `frame.hpp`, `window.hpp` |

### Why the UI includes are layered this way

`window.hpp` must not include `animation.hpp`, and `animation.hpp` must not
include `frame.hpp`. `Frame` and `Button` depend on `Window` (they register
themselves via `Window::addObject()`), while `AnimationExecution<T>` needs
complete `Frame`/`Button`/`Shape` types.

The resolution is:

1. `window.hpp` knows only the abstract `Animatable` interface.
2. `animation.hpp` knows only plain data.
3. `run.hpp` sits at the top of the UI stack and includes both.

This breaks the cycle and makes every header independently compilable.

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
    anim.color    = {true, Color::RGB_RED, Color::RGB_BLUE};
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

---

## Core namespaces

| Namespace | Contents |
|---|---|
| `Pixel` | `Screen`, `Shape`, `Rotation`, `Scale`, `LifetimeToken` |
| `Pixel::UI` | `Window`, `Drawable`, `Animatable`, `Frame`, `Button`, `Animation`, `Run` |
| `Pixel::OBJ` | `Shape`, `Object`, `Text`, `rectangle()`, `line()`, `circle()`, `rounded()` |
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

### Pixel and object access

```cpp
bool setPixel(unsigned int x, unsigned int y, std::uint32_t color);
bool getPixel(unsigned int x, unsigned int y, std::uint32_t& color) const;
void clear();

bool addObject(Drawable* object);  // deduplicates by pointer
```

`setPixel()` treats out-of-bounds coordinates as a successful no-op;
`getPixel()` returns `false` for out-of-bounds coordinates.

### Input state

`mouseX`, `mouseY`, `mouseLeftDown`, `mousePressed`, `mouseReleased`.
`mousePressed` / `mouseReleased` are edge flags reset at the start of every
`update()`; `mouseLeftDown` is refreshed from `SDL_GetMouseState()`.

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

`Frame::update()` copies its bounds onto `content.button` and `content.shape`.
This is why animating a frame's position also moves its content, while
animating a shape directly is applied **after** the frame update in the same
frame (animations run after drawables).

Additional animatable properties on `Frame`:

```cpp
Pixel::Rotation rotation;   // x, y, z in degrees (data only for now)
Pixel::Scale    scale;      // x, y factors (data only for now)
float           opacity;    // 0..1 (data only for now)
float           cornerRadius;
```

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
button.style.color  = Color::RGB_DARKGREEN;
button.style.rounded = true;
button.style.cornerRadius = 12.0f;
button.action.onClick = []() { /* ... */ };
```

| Group | Fields |
|---|---|
| `bounds` | `x`, `y`, `width`, `height` |
| `text` | `text`, `size`, `color`, `disabledColor`, `center` |
| `style` | `color`, `hoverColor`, `pressedColor`, `disabledColor`, `rounded`, `smooth`, `cornerRadius` |
| `state` | `hover`, `leave`, `click`, `lclick`, `pressed`, `enabled`, `visible` |

`Button` is **not copyable and not movable**: it owns a
`std::unique_ptr<OBJ::Text>` for its runtime label. Return it by reference, not
by value:

```cpp
Pixel::UI::Button& makeButton(Pixel::UI::Window& window) {
    static Pixel::UI::Button button;
    button.create(window);
    return button;
}
```

`Button` also carries `rotation`, `scale`, and `opacity`.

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
```

Notes for developers:

- `circle()` keeps 360 control points. `updateCircleDeformation()` is
  **O(360²)** per call because every point considers every changed point.
- `deformCircle()` expects a 1-based point index (`1..360`).
- `rounded()` uses the **absolute** coordinates in `bodyCorner`; unlike
  `rectangle()`, it does not use `shape.x` / `shape.y`.
- `smooth = true` selects the coverage-based antialiasing path.

### Text

`Pixel::OBJ::Text` wraps a FreeType face and a Fontconfig lookup.

```cpp
Pixel::OBJ::Text text(40, 40, "Hello");
text.size  = 24;
text.color = Color::RGBA_WHITE;

bool ready = text.isReady();
text.setFont("DejaVu Sans");
text.setSize(32);

int ascender, descender;
text.getVerticalMetrics(ascender, descender);
int w = text.getWidth();

text.draw(window);
```

Implementation details:

- A process-wide `FontRuntime` owns the `FT_Library`.
- Font families are resolved through `FcFontMatch()`; fallback order is
  `sans-serif`, `DejaVu Sans`, `Liberation Sans`.
- UTF-8 is decoded manually (`decodeUTF8`), malformed sequences become `U+FFFD`.
- Kerning and grayscale/mono glyph bitmaps are supported; `blendPixel()`
  composites using source and destination alpha.
- `Text` is non-copyable and non-movable; allocate it or keep it by reference.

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
anim.color        = {true, Color::RGB_RED,
                          Color::RGB_BLUE};    // uint32_t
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

### Numeric safety

All interpolation is performed in `double`, then converted with explicit
clamping:

| Helper | Behavior |
|---|---|
| `finiteOr(v, fallback)` | returns `fallback` for `NaN`/infinity |
| `interpolate(a, b, t)` | `a + (b - a) * t` in `double` |
| `interpolateToInt` | rounds and clamps to `int` range |
| `interpolateToUnsigned` | rounds and clamps to `0 .. UINT_MAX` |
| `interpolateToFloat` | clamps to the `float` range |
| `toOpacity` | clamps to `0 .. 1` |
| `interpolateColor` | interpolates each byte, rounds, clamps `0..255` |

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

Boolean properties use `start` until `t >= 1`, then switch to `end`.
`rotation`, `scale`, and `opacity` are prepared data: they are stored and
interpolated but not yet consumed by the renderer.

---

## Render pipeline

`Window::render()` clears the software buffer, then every registered
`Drawable::draw()` writes into it. Drawing primitives write through
`Target::setPixel()`, so the same code works with `Window` and `_Screen::Screen_`.

```
Drawable::draw(Window&)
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

screen.clear(Color::RGB_BLACK);
OBJ::rectangle(screen, shape);
Pixel::IO::render(screen);
```

`Init::FrameBuffer` opens `/dev/fb0`, reads `fb_var_screeninfo` and
`fb_fix_screeninfo`, validates dimensions and channel bitfields, and `mmap()`s
the device. `setPixel()` converts RGBA to the framebuffer's channel layout;
`getPixel()` converts back to `0xAARRGGBB`.

`Help::isDISPLAY()` checks `DISPLAY` / `WAYLAND_DISPLAY` to decide whether a
desktop backend is available.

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
- `Text` caches a single `FT_Library` per process but re-runs
  `FT_Set_Pixel_Sizes()` on each `draw()`, `getWidth()`, and metrics query.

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

---

## Known limitations

- **`Pixel::IO` globals are not `inline`.** `objects`, `addPixel()`,
  `render()`, and `clear()` in `src/IO/render.hpp` have external linkage. This
  is fine for the current single-TU executable but will cause multiple-definition
  errors if the headers are included from several `.cpp` files. Mark them
  `inline` before splitting the project.
- **Rotation, scale, and opacity are not rendered yet.** They are stored and
  animated but the SDL/text primitives ignore them.
- **`Button` is non-copyable.** Return it by reference from factory helpers.
- **`Frame` content is non-owning.** `content.text`, `content.button`, and
  `content.shape` must outlive the frame. The lifetime token covers animations,
  not these content pointers.
- **Fixed-size circle control array.** `Shape::corner` has exactly 360 entries.
- **Framebuffer backend is Linux-specific** and needs access to `/dev/fb0`.
- **`Window::width`/`height` are `const`.** Resizing the SDL window does not
  resize the pixel buffer.

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `Pixel::std::...` compiler errors | A `namespace Pixel {` was left unclosed in a header; check brace balance. |
| `invalid use of incomplete type 'Frame'` | `run.hpp` must be included after `frame.hpp`/`pixel.hpp`; do not include `animation.hpp` alone when calling `apply()`. |
| `undefined reference to ...updateAnimations` | Stale design: use `Run` / `Animatable` instead of a free helper function; do a clean rebuild. |
| `use of deleted function Button::Button(const Button&)` | Do not return `Button` by value; return `Button&`. |
| `ISO C++ forbids converting a string constant to char*` | Use `std::string name` / `setName()`; do not assign literals to `char*`. |
| `static assertion failed: Pixel::UI::Run supports only ...` | The animated type is not `Frame`, `Button`, or `OBJ::Shape`. |
| Animation disappears immediately | `duration` is `0`, `finished()` became true, or the target's lifetime token expired. |
| Nothing moves | The property's `enabled` flag is `false`, or `window.update()` is not called in the loop. |
| Fonts do not render | Fontconfig could not find a font; try `text.setFont("/path/to/font.ttf")`. |
| Framebuffer init fails | No `/dev/fb0` permissions; check user group or run from a TTY. |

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
├── src/
│   ├── lifetime.hpp     LifetimeToken
│   ├── transform.hpp    Rotation / Scale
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
│   └── shell.hpp        shell helpers
└── .vscode/
    ├── tasks.json
    └── c_cpp_properties.json
```
