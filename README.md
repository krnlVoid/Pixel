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
recall. Every Pixel process also exposes a local **Pixel-Control-Plane**, so any
shell can inspect, read and manipulate any other Pixel program over IPC; see
[Shell](#shell) and [Pixel-Control-Plane](#pixel-control-plane).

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
   - [Canonical API and compatibility](#canonical-api-and-compatibility)
7. [Window](#window)
   - [Render scale and output size](#render-scale-and-output-size)
   - [Static-frame cache](#static-frame-cache)
8. [Drawable objects](#drawable-objects)
   - [Attachment graph](#attachment-graph)
   - [Frame](#frame)
   - [Button](#button)
9. [Object primitives](#object-primitives)
   - [Dezimal math](#dezimal-math)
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
    - [Supersampling](#supersampling)
15. [Shell](#shell)
    - [Header-only main.cpp](#header-only-maincpp)
    - [Entry points and lifecycle](#entry-points-and-lifecycle)
    - [Help and system commands](#help-and-system-commands)
    - [Mixed syntax](#mixed-syntax)
    - [Command chains and short-circuiting](#command-chains-and-short-circuiting)
    - [History and keys](#history-and-keys)
    - [Input events from Pixel::IO](#input-events-from-pixelio)
    - [UI::Button integration](#uibutton-integration)
    - [Pixel-Control-Plane](#pixel-control-plane)
    - [Pixel::IO text layer](#pixelio-text-layer)
    - [View and session API](#view-and-session-api)
    - [Rendering model](#rendering-model)
    - [Measured shell cost](#measured-shell-cost)
16. [Performance and system internals](#performance-and-system-internals)
    - [Static cache and supersampling](#static-cache-and-supersampling)
17. [Extending the library](#extending-the-library)
18. [Known limitations](#known-limitations)
19. [Troubleshooting](#troubleshooting)
20. [Project layout](#project-layout)

---

## Requirements

| Dependency | Purpose | CMake detection |
|---|---|---|
| C++20 compiler | Uses `if constexpr`, `requires` expressions and inline variables | `CMAKE_CXX_STANDARD 20` |
| CMake ≥ 3.16 (≥ 3.24 for `cmake-configure.sh` / `--fresh`) | Build driver | `cmake_minimum_required` |
| SDL2 | Window, renderer, streaming texture, events | `find_package(SDL2 REQUIRED)` |
| FreeType | Glyph loading and rasterization | `find_package(Freetype REQUIRED)` |
| Fontconfig | Last-resort font family lookup | `pkg_check_modules(FONTCONFIG REQUIRED fontconfig)` |
| pkg-config | Required by CMake to query Fontconfig | `find_package(PkgConfig REQUIRED)` |
| Bundled TTF fonts | Default `Inter`, `JetBrainsMono`, DejaVu fallbacks | `fonts/` + `PIXEL_FONT_DIR` |
| POSIX headers (`<linux/fb.h>`, `<sys/socket.h>`, `<termios.h>`, `<unistd.h>`) | Framebuffer backend, control-plane sockets, raw TTY input | system headers |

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

The VS Code workspace provides five tasks:

- `CMake: Configure` — runs `sh cmake-configure.sh`. That script resets the
  CMake cache with `--fresh` (build outputs are kept), selects Ninja if available (otherwise
  `make`), passes the detected program as `CMAKE_MAKE_PROGRAM`, and enables
  `PIXEL_BUILD_BENCHMARKS`. This avoids the
  `no such file or directory: /usr/bin/gmake` failure when the environment has
  no `gmake` symlink, without fragile nested shell quoting in `tasks.json`.
- `CMake: Build` — configures first, then builds only the `Pixel` target
  (`--target Pixel`); benchmarks are configured but not compiled by this task
- `CMake: Build Window` — builds the `PixelWindow` frontend (setup 1)
- `CMake: Build Screen` — builds the `PixelScreen` frontend (setup 2)
- `C/C++: g++ build active file` — a generated VS Code task; **do not use it for
  project sources**. It has no `-std=c++20`, no `-Iinclude -Isrc` and no
  SDL2/FreeType/Fontconfig flags, so it cannot compile any file of this repo.

If no build type is selected, `CMakeLists.txt` defaults to `Release`. Measured
against the same machine, `-O0` makes the 45°/1.5× transform **4.72×** slower
and the smooth filled circle **4.86×** slower; see
[Unoptimised build](#unoptimised-build). Pass `-DCMAKE_BUILD_TYPE=Debug`
explicitly if you need debug symbols.

Because the project is header-only, a direct dynamic compile also works:

```bash
g++ -O3 -std=c++20 example/main.cpp \
    -Iinclude -Isrc \
    $(pkg-config --cflags --libs sdl2 freetype2 fontconfig) \
    -o Pixel
```

`benchmark/bench.hpp` includes `<color.hpp>` explicitly because it uses
`Color::RGBA_BLACK` directly; it includes no other project header that could
supply the constant. The verified toolchain here is `/usr/bin/g++` (GCC 13.3.0).
The same `-Iinclude` path that makes `pixel.hpp` work makes `<color.hpp>` work;
see [Troubleshooting](#troubleshooting).

CMake builds three single-translation-unit executables: `Pixel` from
`example/main.cpp`, `PixelWindow` from `example/main_window.cpp` and
`PixelScreen` from `example/main_screen.cpp`. `Pixel` starts the header-only
shell first; the animation demo below it is reached only after the shell
returns (`exit`, `quit`, `Ctrl-C` or EOF). The shell needs **no `shell.cpp`**:
include `pixel.hpp` in your own `main.cpp` and call the entry point directly.

```cpp
#include <pixel.hpp>

int main() {
    return Pixel::Shell::sh() ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

Use `Pixel::Shell::_sh()` instead when you always want the framebuffer/TTY
entry point. The library is header-only, so several `.cpp` files may each
include `<pixel.hpp>`; see [Project layout](#project-layout) for the include-order
note about `button.hpp`.

From another CMake project, add this repository and link the public interface
target; it carries the include paths, SDL2/Freetype/Fontconfig dependencies and
the bundled-font definition:

```cmake
add_subdirectory(path/to/Pixel pixel-build EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE Pixel::Pixel)
```

### Two frontends (window vs. screen)

For TTY work you can now pick the display backend explicitly instead of
relying on `sh()`'s automatic `DISPLAY` check:

| Setup | CMake target | Source | Entry point | Use when |
|---|---|---|---|---|
| SDL window | `PixelWindow` | `example/main_window.cpp` | `Pixel::Shell::sh(window)` | Desktop session with `DISPLAY` / `WAYLAND_DISPLAY` |
| Framebuffer / TTY | `PixelScreen` | `example/main_screen.cpp` | `Pixel::Shell::_sh(screen)` | Real virtual console (e.g. `Ctrl+Alt+F3`) with `/dev/fb0` access, no SDL |

```bash
cmake --build build --target PixelWindow
./build/PixelWindow

cmake --build build --target PixelScreen
# run this one from a real TTY, not from SSH or a terminal emulator:
./build/PixelScreen
```

- `PixelWindow` creates a 900×490 `UI::Window`; `sh(window)` owns the shell's
  60 fps loop and returns on `exit`, `quit`, `Ctrl-C` or window close.
- `PixelScreen` creates **no** SDL window. `_sh(screen)` calls `screen.init()`,
  switches stdin to raw mode and draws through `renderTTY()`; it returns on
  `exit`, `quit`, `Ctrl-C` or EOF.
- `PixelScreen` refuses to start when it is **not** on a Linux virtual console
  (desktop terminal, SSH, pty). It recognises `/dev/ttyN` via stdin, `SUDO_TTY`
  or sudo's own stdin, so `sudo` on a real VT still works. It exits before
  touching `/dev/fb0`. Switch with `Ctrl+Alt+F3`/`F4` first.
- `/dev/fb0` must be accessible to the user (e.g. membership in group `video`).
  Without framebuffer permissions the screen setup returns `EXIT_FAILURE` —
  use `PixelWindow` or `Pixel::Shell::_sh(std::cin, std::cout)` there.
- `Pixel` remains the demo target: it starts the streams shell and then runs
  the SDL animation demo from `example/main.cpp`.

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
./build/pixel_render_scale_test
./build/pixel_polygon_test
./build/pixel_dezimal_test
./build/pixel_bind_test
./build/pixel_structured_api_test
./build/pixel_shell_bench
./build/pixel_shell_test
```

They use the same default `Release` flags as `Pixel`. `cmake-configure.sh`
chooses Ninja or make and passes `--fresh`; with CMake older than 3.24, delete
`build/` first.

> **CMake details.** `project(Pixel LANGUAGES CXX)` enables C++ only.
> A shared `pixel_deps` interface target passes Fontconfig include directories
> **and** `FONTCONFIG_LIBRARY_DIRS`, so non-standard library paths work. The
> imported targets `SDL2::SDL2` and `Freetype::Freetype` are used when present;
> older CMake packages that only expose `${SDL2_LIBRARIES}` /
> `${FREETYPE_LIBRARIES}` get local interface-target fallbacks.

A complete issue inventory, including bugs found during the 2026-11-29 audit
that were not previously listed here, lives in [`ISSUES.md`](ISSUES.md). Each
entry carries its own status; the remaining open design items are listed
explicitly there and in [REVIEW.md](REVIEW.md).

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
  separate library artifact is produced; both object queues are `inline` too.
- **Software framebuffer first.** All drawing writes to `std::uint32_t` pixels;
  SDL is only the presentational backend.
- **Separation of data and execution.** `Animation` is plain data;
  `AnimationExecution<T>` owns the clock and applies the values.
- **Non-owning UI relationships.** `Frame::content` and the generic
  `Pixel::Bind` attachment graph store pointers only; referenced objects must
  outlive their parents.
- **Weak lifetime tracking.** Animations never keep their target alive. See
  [LifetimeToken](#lifetimetoken-and-object-lifetime).

---

## Include graph and header responsibilities

| Header | Responsibility | Notable dependencies |
|---|---|---|
| `include/pixel.hpp` | Umbrella include; aliases `Pixel::Screen`, `Pixel::Shape` | all public subsystems |
| `include/color.hpp` | `Color::RGB_*` / `Color::RGBA_*` constants | — |
| `include/help.hpp` | global `::Help::isDISPLAY()` and Linux system includes (`<linux/fb.h>`) | `color.hpp` |
| `include/Dezimal.hpp` | `Dezimal`, `PI` constants and decimal math helpers | — |
| `src/lifetime.hpp` | `Pixel::LifetimeToken` | `<memory>` |
| `src/render_scale.hpp` | `validRenderScale`, `clampRenderScale`, `scaledDimension`, `downsamplePixel` | `Dezimal.hpp` |
| `src/geometry_scale.hpp` | Temporary, templated `ShapeGeometryGuard` / `TextGeometryGuard` for draw-time scaling | `Dezimal.hpp` |
| `src/bind.hpp` | `Pixel::Bind`, `Pixel::Bindable<T>`, attachment registry and placement, `Bind::NoScale` | `Dezimal.hpp`, `geometry_scale.hpp`, `lifetime.hpp`, `transformed.hpp` |
| `src/transform.hpp` | `Pixel::Rotation`, `Pixel::Scale`, `Pixel::Transform`, decimal angle math | `Dezimal.hpp` |
| `src/transformed.hpp` | `Pixel::TransformedTarget<T>` render adapter | `transform.hpp` |
| `src/obj/obj.hpp` | `Object`, `Shape`, rectangle/line/circle helpers, shared polygon rasteriser, circle deformation, `OBJ::Help::objects` / `Help::render()` / `Help::fillPolygon()` | `screen.hpp`, `help.hpp`, `lifetime.hpp`, `transform.hpp`, `bind.hpp` |
| `src/obj/obj2.hpp` | `rounded()` and `polygon()` rasterisation, `regularPolygon()`, `Polygon`, `ShapeType`, `OBJ::draw()` | `obj.hpp`, `transformed.hpp` |
| `src/obj/text.hpp` | `OBJ::Text`, `FontPreset` presets, FreeType runtime, Fontconfig fallback | `obj2.hpp`, `lifetime.hpp`, `bind.hpp` |
| `src/IO/screen.hpp` | `_Screen::Screen_`, framebuffer mmap backend, `Screen` render scale and `present()` | `help.hpp`, `render_scale.hpp`, `control.hpp` |
| `src/IO/render.hpp` | `Pixel::IO` object list and `render()` (see note below) | `screen.hpp`, `text.hpp` |
| `src/IO/text.hpp` | `Pixel::IO` text I/O: lines, quoting, raw stdin, scroll helpers, `TextInput` / `TextOutput`, TTY render | `<termios.h>`, `<unistd.h>` |
| `src/IO/control.hpp` | Pixel-Control-Plane `Registry`, Unix socket `Server`, client `request()`, target discovery, percent encoding | `<sys/socket.h>`, `<sys/un.h>`, `<thread>` |
| `src/UI/window.hpp` | `Animatable`, `Drawable`, `Window` | SDL2, `help.hpp`, `control.hpp`, `bind.hpp`, `render_scale.hpp` |
| `src/UI/button.hpp` | `UI::Button` | `window.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp`, `transformed.hpp`, `bind.hpp` |
| `src/UI/frame.hpp` | `UI::Frame` | `button.hpp`, `obj.hpp`, `obj2.hpp`, `text.hpp`, `lifetime.hpp`, `transform.hpp`, `transformed.hpp`, `geometry_scale.hpp`, `bind.hpp` |
| `src/UI/animation.hpp` | `UI::Animation` — data only | `color.hpp`, `Dezimal.hpp` |
| `src/UI/run.hpp` | Interpolation, `AnimationExecution`, `RunTarget`, `Run` | `animation.hpp`, `frame.hpp`, `button.hpp`, `window.hpp`, `lifetime.hpp` |

> **Two object queues exist.** `Pixel::OBJ::Help::objects` in `obj.hpp` and
> `Pixel::IO::objects` in `render.hpp` are both `inline`, so either header can
> be included from several translation units. `Pixel::IO::addPixel()` stores a
> 1×1 rectangle with the requested color and `Pixel::IO::render()` draws it
> with 64-bit extent checks; out-of-range rectangles are rejected instead of
> wrapping around the framebuffer.

### Why the UI includes are layered this way

`window.hpp` must not include `animation.hpp`, and `animation.hpp` must not
include `frame.hpp`. `Frame` and `Button` depend on `Window` (they register
themselves via `Window::addObject()`), while `AnimationExecution<T>` needs
complete `Frame`/`Button`/`Shape` types.

The resolution is:

1. `window.hpp` knows only the abstract `Animatable` interface.
2. `animation.hpp` knows only plain data.
3. `run.hpp` sits at the top of the UI stack and includes both.

This breaks the cycle. Every header except `src/UI/button.hpp` compiles
standalone with `g++ -std=c++20 -fsyntax-only`; `button.hpp` needs a translation
unit that has already included `frame.hpp` (so `UI::Frame` is complete before
`drawChildren()` instantiates it). `src/obj/obj2.hpp` has a `#pragma once`
guard, so including it twice in the same translation unit is safe.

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
    text.style.color = Color::RGBA_WHITE;

    Pixel::UI::Frame frame(window);
    frame.geometry = {40, 40, 200, 60};
    frame.content.text = &text;

    Pixel::UI::Animation anim;
    anim.position = {true, 40, 40, 400, 300};
    anim.color    = {true, Color::RGBA_RED, Color::RGBA_BLUE};
    anim.timing.duration = 2000;
    anim.timing.loop     = true;

    Pixel::UI::Run run(window);
    run << frame << anim;

    while (window.state.running) {
        window.update();
        window.render();
    }

    window.close();
    return 0;
}
```

A fuller example covering all three animation targets is in `example/main.cpp`.

> **Quality vs. work.** `window.setRenderScale(Dezimal("1.5"))` renders into a
> 1.5× internal buffer and presents it at the window's current size; the same
> API exists on `Pixel::Screen`. Static scenes are rasterised once and only
> presented afterwards. If you mutate a drawable or the pixel buffer directly,
> call `invalidate()` on it (or on the window) so the cache sees the change;
> animations, input, resize, `setPixel()` and `setBgColor()` invalidate
> automatically. See [Render scale and output size](#render-scale-and-output-size)
> and [Static-frame cache](#static-frame-cache).

> **`RGB_*` works everywhere now.** The constants are still `0x00RRGGBB`, but
> all raster paths promote source alpha `0` to `255` (legacy "alpha 0 means
> opaque"). Text, smooth primitives, `Window::setPixel()`, `TransformedTarget`
> and `Screen_::setPixel()` agree. Use explicit `RGBA_*` values when you need a
> genuinely translucent result; real source-over blending is applied on the
> antialiased/compositing paths. Direct `setPixel()` / `rectangle()` writes
> replace the stored color, so translucency there is not composited.

---

## Core namespaces

| Namespace | Contents |
|---|---|
| `Pixel` | `Screen`, `Shape`, `Rotation`, `Scale`, `Transform`, `TransformedTarget`, `LifetimeToken` |
| `Pixel::Detail` | Internal scale helpers (`validRenderScale`, `clampRenderScale`, `scaledDimension`, `downsamplePixel`, geometry guards); public APIs accept `Dezimal`, hot loops stay integer/`double` |
| `Pixel::UI` | `Window`, `Drawable`, `Animatable`, `Frame`, `Button`, `Animation`, `Run`, `ShellView` alias |
| `Pixel::OBJ` | `Shape`, `Object`, `Text`, `ShapeType`, `rectangle()`, `line()`, `circle()`, `rounded()`, `polygon()`, `regularPolygon()`, `draw()` |
| `Pixel::OBJ::Help` | `objects`, `render()`, `fillPolygon()` — a second, working object queue |
| `Pixel::IO` | `objects`, `addPixel()`, `render()`, `clear()`, `RawTerminal`, `readByte()`, `readLine()`, `KeyCode`, `InputEvent`, `InputDecoder`, `readInput()`, `TextInput`, `TextOutput`, `splitLines()`, `joinLines()`, `quoteArgument()`, scroll helpers, TTY render — I/O only |
| `Pixel::Shell` | `Session`, `Value`, `sh()`, `_sh()`, `shellScreen()`, `Help`, `ShellView`, `ShellPalette`, theme/blink helpers |
| `Pixel::Control` | Pixel-Control-Plane: `Registry`, `Server`, `Target`, `request()`, `discoverTargets()`, `encode()` / `decode()`, `log()` |
| `_Screen` | `Screen_`, framebuffer `Init`, with `Screen_::Lifecycle` / `View` / `Pixels` groups |
| `Color` | `RGB_*` and `RGBA_*` constants |

A compact 10-line version of all of this lives in [QUICKSTART.md](QUICKSTART.md).

### Semantic data groups (breaking change)

Flat data members are gone. They now live in purpose-named groups, and there
are deliberately **no proxy fields** for the old spellings. Grouped member
functions remain canonical; old free functions and short top-level aliases keep
working where they never owned data.

| Type | Groups |
|---|---|
| `UI::Window` | `geometry`, `framebuffer`, `upload`, `scene`, `backend`, `identity`, `state`, `input` |
| `_Screen::Screen_` | `geometry`, `framebuffer`, `state`, `identity` |
| `OBJ::Object` / `OBJ::Shape` | `bounds`, `appearance` / `bounds`, `style`, `motion` |
| `OBJ::Polygon` | inherits `Shape`; `bounds()` was renamed to `extents()` so it no longer hides `Shape::bounds` |
| `OBJ::Text` | `geometry`, `content`, `style` (font/cache state stays private) |
| `UI::Button` / `UI::Frame` | `geometry`, `text` / `content`, `style`, `state`, `motion`, `binding`; scaling flag on `Drawable::config` |
| `UI::Animation` / `UI::Run` | `timing` / `binding` |
| `IO::InputEvent` | `identity`, `content` |
| `IO::TextInput` / `IO::TextOutput` | `buffer`, `history` / `buffer` |
| `IO::Control` | `Field::access`, `Action::handler`, `ObjectRecord::identity/runtime/interface`, `RequestResult::response`, `Target::identity` |
| `Shell::Value`, `ExecutionResult`, `SubmitOutcome` | `data`, `outcome`, `outcome` |
| `Shell::Session` | `variables`, `history`, `io`, `state`, `control`, `directory` |
| Shell syntax | `Token::identity/content/location`, `Word::content/location`, `Command::content`, `Block::content`, `Statement::classification/pipeline/assignment/branch/chain` |
| `ShellPalette`, `ShellRect`, `ShellUiButton` | `chrome/semantic/settings/theme`, `geometry`, `identity/widget` |

The canonical type spelling is used consistently in code, tests and docs:
`OBJ::Polygon` with the top-level alias `Pixel::Polygon`.

### Canonical API and compatibility

The grouped paths are the canonical entry points. Flat data fields were moved,
not aliased, so code that reads or writes them must use the group above.

| Canonical | Compatibility path | Note |
|---|---|---|
| `OBJ::Shape::Draw::rectangle` | `OBJ::rectangle` | same function, grouped completion |
| `UI::Window::View::setRenderScale` | `window.setRenderScale()` | identical behaviour |
| `_Screen::Screen_::View::outputSize` | `screen.geometry.outputWidth` / `outputHeight` | returns both at once |
| `Shell::Entry::Streams::run(in, out)` | `Shell::_sh(in, out)` | no mode argument |
| `Shell::Manual::page(name)` | `Shell::Help::topic(name)` | grouped help |
| `Shell::Session::Submit::run(...)` | `session.submit(...)` | keeps the `clearOutput` flag |
| `Shell::ShellView::Presentation::drawTo` | `view.drawTo()` | same draw path |
| `Control::Bus::Typed<T>::get/set/call` | `pixel get/set/call` strings | parses VALUE/ERROR replies |
| `ShellMode::FRAMEBUFFER` / `STREAMS` | `WITH_WINDOW` / `WITHOUT_WINDOW` | old names suggest SDL, but mean `/dev/fb0` |
| `OBJ::Polygon::extents()` | `Polygon::bounds()` | removed: `bounds` is now the `Shape` data group |

`Pixel::Screen`, `Pixel::Shape`, `Pixel::Animation` and `Pixel::ShellView` are
compatibility aliases at the top level. `Dezimal` stays the public scalar type;
the hot loops still use integers and `double`. `smooth` / `style.smooth` mean
antialiasing only. `smoothResize` means geometry grows with the target. Use
`Shape::Rendering`, `Button::Rendering` and `Text::Rendering` for explicit names.

`_sh(in, out, ShellMode::FRAMEBUFFER)` used to ignore the streams and open
`/dev/fb0`. It now uses the streams it was given; the framebuffer entry points
`_sh()` and `_sh(screen)` are unchanged.

---

## Window

`Pixel::UI::Window` owns the SDL resources, the pixel buffer, the drawable list,
and the animation list.

### Construction and lifecycle

| Member | Type | Notes |
|---|---|---|
| `width`, `height` | `int` | **internal render resolution**; normally `outputWidth/Height * renderScale` |
| `outputWidth_`, `outputHeight_` | `int` | current window/output size; read with `outputWidth()` / `outputHeight()` |
| `renderScale_` | `Dezimal` | read with `renderScale()`, change with `setRenderScale()`; default `1` |
| `pixels` | `std::vector<std::uint32_t>` | `width * height` entries at the internal resolution |
| `bgColor` | `std::uint32_t` | fill value for `clear()`; prefer `setBgColor()` to invalidate the cache |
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

Additional lifecycle details:

- `create()` requests `SDL_RENDERER_ACCELERATED` only; there is no software
  fallback. On headless/GPU-less systems it returns `false` (set
  `SDL_RENDER_DRIVER=software` to work around this).
- `create()` is idempotent. Failures destroy every handle created so far, so
  retrying cannot leak a window or renderer.
- `SDL_Init(SDL_INIT_VIDEO)` / `SDL_Quit()` are reference-counted across all
  `Window` instances. Closing one window no longer tears down video for
  another one.
- `Window` is non-copyable. Registered drawables are notified in the
  destructor, so they cannot keep a dangling window pointer.

### Per-frame work

```cpp
void update();
void render();
```

`update()` performs, in order:

1. Synchronises the framebuffer with the renderer output size, then
   `SDL_PollEvent()` — handles `SDL_QUIT`, resize events, mouse motion and left
   button state; every polled event is also offered to `Drawable::onEvent()`.
2. `Drawable::update(*this)` for every registered drawable.
3. `Animatable::update()` for every animation.
4. Removes animations for which `finished()` returns `true`.

`render()` performs:

0. If nothing changed since the last frame (see
   [Static-frame cache](#static-frame-cache)), it skips all rasterisation and
   only presents the cached texture.
1. `clear()` the internal pixel buffer with `bgColor`.
2. `Drawable::draw(*this)` for every registered **root** drawable. Attached
   children have a parent and are drawn by that parent inside its target.
3. `SDL_UpdateTexture()` from `pixels.data()` at internal resolution.
4. `SDL_RenderClear()`, then `SDL_RenderCopy()` from the internal rectangle to
   the current output rectangle, then `SDL_RenderPresent()`. The texture uses
   `SDL_ScaleModeLinear`, so supersampled frames are downsampled smoothly.

`render()` checks both `renderer` and `texture` before presenting, so calling
it before `create()` or after `close()` is safe. A full-frame upload requested
before `create()` is retained and delivered on the first successful present,
which prevents an uninitialized first frame.

### Pixel and object access

```cpp
bool setPixel(unsigned int x, unsigned int y, std::uint32_t color);
bool getPixel(unsigned int x, unsigned int y, std::uint32_t& color) const;
void clear();

int outputWidth() const;
int outputHeight() const;

bool setRenderScale(const Dezimal& value);
const Dezimal& renderScale() const;

std::vector<std::uint32_t> resolveToOutput() const;
bool getOutputPixel(
    unsigned int x, unsigned int y, std::uint32_t& color
) const;

void invalidate();
void setBgColor(std::uint32_t color);

bool addObject(Drawable* object);    // deduplicates by pointer
bool removeObject(Drawable* object); // unregisters by pointer
```

`setPixel()` / `getPixel()` address **internal** coordinates, i.e. up to
`width`/`height`; `getOutputPixel()` and `resolveToOutput()` return the frame at
the window's output size. `setPixel()` treats out-of-bounds coordinates as a successful no-op;
`getPixel()` returns `false` for out-of-bounds coordinates. Both require
`initialized == true`, i.e. `init()` must have succeeded first. Source alpha
`0` is promoted to `255` so `RGB_*` constants are opaque here too. The
constructor rejects non-positive dimensions instead of wrapping the pixel
buffer size.

`addObject()` and `removeObject()` manage a non-owning `Drawable*`; ownership
stays with the caller. `Frame` and `Button` unregister themselves in their
destructors, and `Window`'s destructor clears their back-pointer, so either
destruction order is safe. `removeObject()` returns `false` when the pointer
was not registered.

### Input state

`mouseX`, `mouseY`, `mouseLeftDown`, `mousePressed`, `mouseReleased`.
`mousePressed` / `mouseReleased` are edge flags reset at the start of every
`update()`; `mouseLeftDown` is refreshed from `SDL_GetMouseState()`.

`SDL_GetMouseState(&mouseX, &mouseY)` runs after event polling and overwrites
the coordinates taken from motion/button events. Mouse coordinates arrive in
window coordinates and are scaled into the pixel buffer, then clamped, so
hit-testing stays correct at any size (including HiDPI displays).

### Resizing

Windows are created with `SDL_WINDOW_RESIZABLE`. Whenever the window or the
renderer output changes size, `update()` (and a resize event) recalibrates the
framebuffer:

- `outputWidth()` / `outputHeight()` follow the renderer output size (physical
  pixels on HiDPI displays). `width` / `height` are then recomputed as
  `output * renderScale`; at scale `1` one buffer pixel maps to one output pixel.
- `pixels` is rebuilt and cleared with `bgColor`; all dirty rectangles are
  dropped and a full texture upload is scheduled for the next `render()`. The
  scene is invalidated automatically, so a static frame is redrawn after resize.
- The streaming texture is only recreated when it cannot hold the new frame,
  which keeps rapid resizing (dragging the window border) cheap. It keeps a
  small capacity margin and only the logical area is uploaded and copied.
- Every registered `Drawable` receives
  `onWindowResized(Window&, int width, int height)` before it sees the SDL
  event, so cached layout/geometry can be rebuilt. The two values are the new
  **output** dimensions; internal dimensions follow from the current render
  scale. The default implementation is a no-op.

```cpp
bool setSize(int newWidth, int newHeight); // output size, not internal size
bool resizeTo(int newWidth, int newHeight); // same, without moving the SDL window
```

`setSize()` takes **output** dimensions, resizes the real SDL window and then
re-derives the internal buffer from the current render scale; with no SDL
window it only resizes the CPU buffer. `resizeTo()` does the same calibration
without touching the SDL window. Output dimensions are exposed as read-only
Pixel-Control values `outputWidth` / `outputHeight`. The control values `width`
and `height` are **asymmetric**: reading returns the internal render resolution,
while writing calls `setSize()` with that value as an *output* dimension (keeping
the current other output dimension). They are therefore not symmetric aliases
when the render scale is not `1`. Invalid dimensions are rejected. Mouse
coordinates are mapped from window/output space into the
internal buffer, so hit-testing remains correct at any scale.

#### Smooth resize (opt-in)

Objects can grow a little with the window instead of staying at their authored
pixel size:

```cpp
shape.style.smoothResize = true;         // Shape
button.style.smoothResize = true;        // Button
frame.config.smoothResize = true;         // Frame / any Drawable
text.style.smoothResize = true;          // OBJ::Text
window.geometry.resizeSmoothStrength = 0.5; // 0 = off, 1 = follow ratio to the 0.6..1.8 clamp (default 0.35)
```

`shape.style.smooth` and `button.style.smooth` stay antialiasing-only flags; scaling
is always a separate opt-in. The factor is damped and clamped to `0.6..1.8`,
so doubling the window grows an object by 35 % by default. It is always
measured against the size the `Window`
was constructed with, never against the previous resize event, so dragging back
and forth does not accumulate scaling. A `Frame` also enables scaling when its
content shape/button/text opted in.

Scaling is applied while drawing (and to button hit-testing); the objects'
`x/y/width/height` and animation values are **not** mutated. This means a
running `Run` animation keeps full control of the real geometry while the
rendered result follows the window smoothly. `Window::resizeScale()` is public
for custom drawables that want the same behaviour. Only `Frame` and `Button`
apply the flags automatically: a directly drawn `Shape`/`Text` needs an explicit
`window.effectiveScale(window.geometry.resizeScale())` passed to `OBJ::draw()` /
`Text::draw()`, because those functions do not read the flags themselves.

### Render scale and output size

Render scale is a quality/performance trade-off: the scene is rasterised at a
higher or lower internal resolution and then presented at the **unchanged**
window size. The public value is a `Dezimal`; dimensions and hot loops are
resolved once into integers / `double`.

```cpp
window.setRenderScale(Dezimal("1.5")); // 1.5x internal resolution
window.setRenderScale(Dezimal("1"));   // default: old behaviour
```

- Valid values are finite and within `0.25..4`; invalid input returns `false`
  and leaves the old scale untouched. `renderScale()` returns the active
  `Dezimal`. Changing the scale rebuilds the buffer at the same output size,
  notifies drawables via `onWindowResized()` and invalidates the scene.
- `width` / `height` are `ceil(output * scale)`; `outputWidth()` /
  `outputHeight()` remain the window size. `setSize()` and window resizing keep
  the scale, so only the internal resolution changes.
- SDL creates the streaming texture with `SDL_ScaleModeLinear` at a capacity
  at least as large as the internal resolution; only the logical area is
  uploaded and copied. CPU-only hosts
  use `resolveToOutput()` or `getOutputPixel()`, which average the internal
  pixels belonging to each output pixel (`Pixel::Detail::downsamplePixel`).
- Built-in drawables combine this scale with their opt-in `smoothResize` scale
  through `Window::effectiveScale()`. `Frame`, `Button`, `Shape`, `Text` and
  attached children receive the same scale; geometry guards restore the
  authored values after drawing, so animations keep owning the real bounds.
  Custom drawables can use `effectiveScale()` and the shared
  `Pixel::Detail::ShapeGeometryGuard` / `TextGeometryGuard`.
- The Pixel-Control values `renderScale` (read/write), `outputWidth` and
  `outputHeight` (read-only) expose the same state. `Pixel::Screen` has the
  identical `setRenderScale()` / `renderScale()` API.

### Static-frame cache

`Window::render()` is retained-mode. It sums the `revision()` of every
registered drawable and skips rasterisation when all of the following hold:

- no scene-level invalidation is pending;
- no drawable revision changed since the last frame;
- no texture upload is pending and no dirty rectangle is queued;
- the effective background colour is unchanged.

The cached frame is still presented, so the window stays visible; only
`clear()`, drawing, blending and texture uploads are skipped. A static example
frame drops from `2999.8 µs` to `0.2 µs` per CPU render call.

`Drawable` supplies `revision()` and `invalidate()` for this purpose. Built-in
sources invalidate automatically: animation activity, SDL events, adding or
removing objects, adding animations, `setPixel()`, `setBgColor()`, resize,
render-scale changes and button hover/press/click/leave transitions. For direct
writes to the public `Window::pixels` vector, call `window.invalidate()` **and**
set `window.upload.needsFullUpload = true`, or write through `setPixel()` instead.
`invalidate()` alone only forces another draw pass; it does not schedule a
texture upload for those pixels.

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
    virtual void onWindowResized(Window&, int width, int height) {}
    virtual void onWindowDestroyed(Window&) {} // clear cached Window* here
    bool smoothResize = false; // opt-in for gentle scaling with the window

    std::uint64_t revision_ = 0;
    void invalidate() { ++revision_; }
    std::uint64_t revision() const { return revision_; }

    virtual ~Drawable() = default;
};
```

`revision()` / `invalidate()` are the retained-mode cache hook. Call
`invalidate()` when drawable state changes outside `Window::update()` or
`Window::setPixel()`. `onEvent()` and `onWindowResized()` are optional and default to no-ops, so
existing drawables are unaffected. `Pixel::Shell::ShellView` uses `onEvent()`
for SDL text input and key presses; override `onWindowResized()` when an object
caches dimensions or layout that depends on the window size. `Window`'s
destructor calls `onWindowDestroyed(*this)`, so a drawable holding a `Window*`
should clear it there.

### Attachment graph

`Pixel::Bindable<T>` adds Unreal/Unity-style attachments to `Shape`, `Text`,
`Button` and `Frame`. Any of them can be the parent or the child:

```cpp
Pixel::Bind::Placement place;
place.anchorX = 0.5;   // 0..1 inside the parent
place.anchorY = 0.5;
place.offsetX = 10;    // pixels
place.offsetY = 0;
place.zOrder  = 2;     // higher values are drawn later
place.rotation = 0;    // degrees, inside an untransformed host
place.scaleX = 1;      // extra child-only scale
place.scaleY = 1;

polygon.attach(text, place);
frame.attach(button);
shape.attach(frame);

// Optional: derive the child's size from its host.
place.followSize = true;
place.sizeX = 1;       // fraction of the host width
place.sizeY = 1;       // fraction of the host height
```

Attachment is **persistent**, not a draw-time hack. `Pixel::Bind::sync()` runs
at the end of every `Window::update()` and at the start of a draw pass before any
temporary scale guard is installed. It walks the graph from root hosts to
nested children and writes the resulting position/size/opacity into each child.
Moving or resizing a `Frame` or any host `Shape` therefore updates `x/y` that
user code and the next update can read; hit-testing and animations in the
current update still see the previous sync. Rotation/scale of the host
reach attached children through the shared `TransformedTarget` used for
drawing, so text follows a rotating/scaling polygon as well.

`followPosition` and `followOpacity` default to `true`; `followSize` defaults
to `false`. Setting `followPosition = false` lets an object keep its own
coordinates while still inheriting the host's transform and opacity.
`detach(child)` stops propagation and leaves the child at its last synced
position. Cycles and self-attachments are rejected. Placement rotation and
scale are not re-applied when the host already renders through a
`TransformedTarget`; the host transform still reaches the child.

Attached children are drawn by their parent in `zOrder` and are skipped by
`Window::render()`. `Frame`, `Shape`, `Button` (including shell buttons) and
`ShellView` are all hosts; their attached children are drawn inside the same
target. The legacy `Frame::content` slots keep working and are excluded from
`drawChildren()` so nothing is drawn twice. `detach(child)`,
`attachedCount()` and `isAttached()` are available on every bindable object.
Edges hold weak lifetime tokens, so destroyed children are removed
automatically; `Pixel::Bind::prune()` and `Pixel::Bind::sync()` can be called
explicitly.

`Bind::drawChildren()` forwards the host's render/smooth-resize scale to every
child. Nested `Frame`/`Button`/`Shape`/`Text` children reuse that scale instead
of multiplying it again, and the geometry guard reverts every temporary
coordinate after the draw. A scaled pass does **not** re-run `sync()` while host
geometry is temporarily scaled: the draw entry point has already synced the
authored bounds, so children are scaled exactly once and stay aligned with the
host instead of drifting outwards on resize.

### Frame

`Pixel::UI::Frame` is a container with bounds, state, and content pointers.
The constructor takes a `Window&` and immediately calls `window.addObject(this)`.

```cpp
Pixel::UI::Frame frame(window);

frame.geometry = {x, y, width, height};  // int, int, unsigned, unsigned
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
| `_auto` | `OBJ::polygon()` when the shape has at least three vertices, otherwise `OBJ::rectangle()` |
| `rectangle` | `OBJ::rectangle()` |
| `circle` | `OBJ::circle()` |
| `rounded` | `OBJ::rounded()` |
| `polygon` | `OBJ::polygon()` |

> A positive `Frame::style.cornerRadius` overrides `rectangle` and an `_auto`
> rectangle with `OBJ::rounded()`; `circle` and `polygon` ignore it.

> **Draw order:** `Frame::drawContent()` draws `content.text` first, then
> `content.shape`, then `content.button` (last, so an interactive overlay is
> not hidden). A button stored in `content.button` no longer has to be
> registered with the window separately. Text is still drawn before the shape,
> so a filled shape covers the label unless it is semi-transparent.

`Frame::update()` copies its bounds onto `content.button` and `content.shape` when the frame is visible and enabled.
This is why animating a frame's position also moves its content, while
animating a shape directly is applied **after** the frame update in the same
frame (animations run after drawables).

For `ShapeType::rounded`, a non-zero `Frame::style.cornerRadius` now fills
`bodyCorner` for the frame's bounds automatically. A rounded `Shape` used
directly (outside a frame) still needs absolute corner coordinates filled in,
because `OBJ::rounded()` reads `bodyCorner` rather than `x/y/width/height`.
`ShapeType::polygon` keeps its own vertices, so `Frame::style.cornerRadius` is
ignored for it.
Animation writes through `content.text`, `content.shape` and `content.button`
check only the frame's own lifetime token; the content objects must outlive
both the frame and their animations.

Additional animatable properties on `Frame`:

```cpp
Pixel::Rotation rotation;   // x, y, z in degrees (z drives 2D rotation)
Pixel::Scale    scale;      // x, y factors (rendered)
Dezimal         opacity;    // 0..1 (rendered)
Dezimal         cornerRadius;
```

`Frame::style.cornerRadius` is consumed by `Frame::draw()`: for rectangle and rounded
content it supplies the corner radii used to render the frame's shape. The
animation engine also writes the interpolated value into
`content.button.style.cornerRadius` and `content.shape.bodyCorner[].radius`.

`Frame::transform()` builds a `Pixel::Transform` whose pivot is the centre of
`bounds`. When it is active, `draw()` wraps the target in a
`TransformedTarget` and renders all content through it. With render scale or
smooth resize active, `draw()` delegates to the templated `drawScaled()`; its
children receive the same scale as the frame. See
[Transforms and opacity](#transforms-and-opacity) and
[Render scale and output size](#render-scale-and-output-size).

### Button

`Pixel::UI::Button` is a `Drawable` with hit-testing and an optional callback.

```cpp
Pixel::UI::Button button;
button.setWindow(window);     // sets Button::activeWindow
button.create();              // uses the bound window, else activeWindow
// or: button.create(window);

button.geometry = {40, 140, 160, 50};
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
| `style` | `color`, `hoverColor`, `pressedColor`, `disabledColor`, `rounded`, `smooth` (antialiasing only), `smoothResize` (scaling opt-in), `cornerRadius` |
| `smoothResize` | opt-in for gentle resize scaling (`Drawable` and `Button`) |
| `state` | `hover`, `leave`, `click`, `lclick`, `pressed`, `enabled`, `visible` |

`button.text.font` selects the label's `FontPreset`; changing it is applied on
the next draw.

`Button` is **not copyable** (it owns a `std::unique_ptr<OBJ::Text>` for its
runtime label). It is movable: a move transfers the window registration to the
new address. Animations attached before a move expire, because a moved
`LifetimeToken` is fresh, so prefer returning buttons by reference:

```cpp
Pixel::UI::Button& makeButton(Pixel::UI::Window& window) {
    static Pixel::UI::Button button;
    button.create(window);
    return button;
}
```

Use `clone()` when an actual copy is needed. It copies all settings, resets
transient hover/press flags and gives the copy a fresh lifetime token, but does
not register it with a window:

```cpp
std::unique_ptr<Pixel::UI::Button> copy = button.clone();
copy->create(window);
```

`Button` also carries `rotation`, `scale`, and `opacity`. Its `draw()` uses the
same `TransformedTarget` path as `Frame` when any of them is active. The pivot
is the centre of `bounds`.

> **Note:** hit-testing maps the mouse through the inverse of
> `Button::transform()`, so rotated and scaled buttons respond in their
> transformed footprint. Very small scale factors are rejected as singular.

Further details:

- `setWindow()` still publishes the static `Button::activeWindow` default, but
  a `Window` destructor clears that pointer when it points to the window being
  destroyed, so a destroyed window cannot be reused. Prefer `create(window)`
  explicitly when several windows exist.
- `create(window)` registers the button with `window` and updates
  `boundWindow_` / `Button::activeWindow`; calling it again with a different
  window rebinds those pointers and registers with the new window, but does
  **not** unregister from the previous one. Avoid rebinding a live button.
- `clone()` resets inherited pending press/click flags, but still reacts to the
  current mouse edges on its first `update()` and can fire `onClick` if hovered.
- `action.onClick` is invoked inside `Window::update()` while iterating over
  the window's `objects`. A callback that destroys a drawable or adds new
  objects/animations invalidates that iteration. Defer such work to after the
  update pass.
- Hover, press, click and leave transitions call `Drawable::invalidate()`, so a
  static scene is redrawn only while the button visibly changes.

---

## Object primitives

### Dezimal math

`include/Dezimal.hpp` provides `Dezimal`, an exact decimal number backed by
decimal strings. Geometry and public API math use it instead of binary floating
point: `Shape` radii and vertices, `Polygon`, `Rotation`/`Scale`/`Transform`,
`Frame`/`Button` opacity and corner radii, the animation fields, and the
interpolation in `Run`.

```cpp
Dezimal radius("0.5");
Dezimal angle = Dezimal(-90) * DEG_TO_RAD;

// PI, TWO_PI, HALF_PI, DEG_TO_RAD, RAD_TO_DEG and EPSILON are Dezimal values.
Dezimal x = Dezimal("0.5") + cos(angle) * radius;

float asFloat = x;              // implicit conversion at API boundaries
double asDouble = x.toDouble();
int asInt = Dezimal("7.9").toInt();  // 7
```

`+`, `-`, `*`, `/`, comparisons, `abs`, `sqrt`, `hypot`, `sin`, `cos`, `floor`,
`ceil`, `round`, `trunc`, `min`, `max` and `clamp` all work on `Dezimal`. Plain
`int`, `float` and `double` values convert implicitly, so existing calls such
as `poly.add(0.5f, 0.2f)` or `rotation.z = 30.0f` still compile. `add()`,
`contains()` and `deformCircle()` reject non-finite floats explicitly; elsewhere
such input throws `std::invalid_argument` during conversion.

Division computes at most `Dezimal::precision() + 4` fractional digits
(36 by default at precision 32; `Dezimal::setPrecision(n)` changes it) and stops
early when the remainder becomes zero. Only the performance-critical rasteriser
and the fixed-point resampling inner loop stay on integers/floats. `Dezimal` is
the public API boundary, but `double` is used internally for transform setup
(`src/transform.hpp`), circle deformation, rounded-corner tessellation and
regular-polygon generation (`src/obj/obj.hpp`, `src/obj/obj2.hpp`), resampler
setup (`src/transformed.hpp`) and animation progress, not only at SDL/FreeType
calls. See [pixel_dezimal_test](#building) for the arithmetic checks.

### Shape

`Pixel::OBJ::Shape` is the shared geometry/color carrier for rectangles,
circles, rounded polygons, arbitrary polygons, and UI content.

```cpp
struct Shape : public Pixel::LifetimeToken {
    unsigned int x, y;
    unsigned int width, height;
    std::uint32_t color;
    bool isFilled;
    bool smooth;        // antialiasing only
    bool smoothResize;  // resize scaling without antialiasing

    struct CirclePoint { ... };  // radii are Dezimal
    struct Point { Dezimal x, y, radius; };

    std::vector<Point> bodyCorner;
    std::array<CirclePoint, 360> corner;
    // Normalised (0..1) vertices relative to x/y/width/height.
    // Point::radius is unused for polygons.
    std::vector<Point> polygon;
    unsigned int circleInfluence;

    Pixel::Rotation rotation;
    Pixel::Scale scale;
    Dezimal opacity;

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
                  const Dezimal& newRadius, unsigned int influence);

template<typename Target>
bool circle(Target& screen, Shape& shape);

template<typename Target>
bool rounded(Target& screen, Shape& shape);

template<typename Target>
bool polygon(Target& screen, const Shape& shape);

bool regularPolygon(Shape& shape, std::size_t sides,
                    const Dezimal& radius = Dezimal("0.5"),
                    const Dezimal& startAngleDeg = Dezimal(-90));

// Transform-aware dispatch (obj2.hpp)
enum class ShapeType { rectangle, circle, rounded, polygon };

template<typename Target>
bool draw(Target& screen, Shape& shape,
          ShapeType type = ShapeType::rectangle);
```

`OBJ::draw()` is the recommended entry point when a shape may carry a
transform. It checks `shape.transform().active()` and, if needed, routes all
output through a `TransformedTarget`. The lower-level `rectangle()` /
`circle()` / `rounded()` / `polygon()` helpers keep their old behaviour and
ignore transform fields.

A pentagon (or any other regular polygon) is two calls:

```cpp
Pixel::OBJ::Shape pentagon;
pentagon.x = 100; pentagon.y = 80;
pentagon.width = 120; pentagon.height = 120;
pentagon.style.color = Color::RGBA_RED;
pentagon.smooth = true;

Pixel::OBJ::regularPolygon(pentagon, 5);       // five vertices, first at top
Pixel::OBJ::draw(window, pentagon, Pixel::OBJ::ShapeType::polygon);
```

For a free-form polygon fill `shape.polygon` yourself with `{u, v, 0}` points
in the 0..1 range. Because the coordinates are relative to the bounds, moving
or resizing the shape — including via `Frame` — moves the polygon with it.
`isFilled = false` draws only the outline.

Notes for developers:

- `circle()` keeps 360 control points. `updateCircleDeformation()` is **O(360)**
  when no radii changed; the **O(360²)** neighbour pass runs only when
  deformation radii actually have to be rebuilt.
- `deformCircle()` expects a 1-based point index (`1..360`).
- `rounded()` uses the **absolute** coordinates in `bodyCorner`; unlike
  `rectangle()`, it does not use `shape.bounds.x` / `shape.bounds.y`.
- `polygon()` uses the **normalised** coordinates in `Shape::polygon`; with
  fewer than three vertices or a zero-sized shape it returns `false`.
- `rounded()` and `polygon()` share the same scanline rasteriser in `obj.hpp`
  (`Internal::rasterizePolygon`), so fill, outline, clipping and `smooth`
  behave identically. `circle()` keeps its specialised 360-point path.
- `smooth = true` selects the coverage-based antialiasing path.
- Smooth blenders use real source-over alpha (with the alpha-`0` → opaque
  promotion), so semi-transparent `RGBA_*` colors stay semi-transparent.
- The smooth outline of `rounded()` uses the same one-hit-per-subsample stamp
  as `circle()`; coverage can never exceed `TOTAL` at corners.
- Each smooth primitive performs exactly one coverage pass.
- Circle radii are reinitialized when `width` / `height` change, so deformation
  state cannot go stale after a resize. `resetCircle()` recomputes all 360 radii
  from the current bounds as `(min(width, height) - 1) / 2`, refreshes each
  point's id, `baseRadius`, `targetRadius` and `lastRenderedRadius`, and returns
  `false` for a zero-sized shape. It is listed above but not demonstrated in
  the example.
- `OBJ::draw()` wraps the target only when the shape transform is active. When
  a `Frame` is already transformed, `Frame::drawShape()` passes its adapter as
  the target and the shape's own transform is not applied a second time.

### Polygon

`Pixel::OBJ::Polygon` (in `obj2.hpp`) **inherits `Shape`**. It uses the same
`Shape::polygon` vertices, fields, `transform()`, `OBJ::draw()` dispatch,
`Frame` content slot and `Run` animation support as `rectangle`, `circle` and
`rounded`. There is no separate renderable and no `Drawable` adapter.

```cpp
Pixel::OBJ::Polygon poly;
poly.style.color = Color::RGBA_RED;
poly.style.smooth = true;
poly.regular(6, 100, 100, 40);     // hexagon, first vertex at top
poly.motion.rotation.z = 30;
poly.motion.opacity = 0.8;

Pixel::OBJ::draw(window, poly, Pixel::OBJ::ShapeType::polygon);
// or: poly.draw(window) / Pixel::OBJ::draw(window, poly)

bool hit = poly.contains(100, 100);  // even-odd, matches the fill rule

Pixel::UI::Frame frame(window);
frame.geometry = {80, 80, 120, 120};
frame.content.shape = &poly;                 // Polygon* is a Shape*
frame.content.shapeType =
    Pixel::UI::Frame::Content::ShapeType::polygon;

Pixel::UI::Run run(window);
run << poly << polygonAnimation;             // same as any other Shape
```

Additional helpers (the inherited `Shape` API is unchanged):

```cpp
bool add(const Dezimal& u, const Dezimal& v); // normalised 0..1 point
bool regular(unsigned sides, const Dezimal& cx, const Dezimal& cy,
             const Dezimal& radius,
             const Dezimal& startAngleDeg = Dezimal(-90));
void clear();
bool valid() const;
void bounds(Dezimal& minX, Dezimal& minY,
            Dezimal& maxX, Dezimal& maxY) const;  // float overload exists
bool contains(const Dezimal& x, const Dezimal& y) const;  // even-odd
Shape toShape() const;                       // explicit Shape copy
template<typename Target> bool draw(Target& target) const;
```

`add()` and `contains()` also have plain-number overloads, and all signatures
accept `float`/`double` literals through implicit `Dezimal` conversion.

`regular()` sets `x/y/width/height` from an absolute centre and radius and
stores the generated points normalised in that box, so position and size
animation keep working. It replaces all vertices atomically; invalid arguments
(fewer than three sides, non-finite or zero radius) leave the polygon untouched.

Any other silhouette is built directly from the inherited `Shape::polygon`
points, either with `add()` or by assigning `Shape::Point` values:

```cpp
Pixel::OBJ::Polygon custom;
custom.x = 102; custom.y = 112;
custom.width = 76; custom.height = 76;

custom.add(0.5, 0.0);
custom.add(0.7, 0.35);
custom.add(1.0, 0.5);
custom.add(0.7, 0.65);
custom.add(0.5, 1.0);
custom.add(0.3, 0.65);
custom.add(0.0, 0.5);
custom.add(0.3, 0.35);

// Equivalent: assign the normalised points directly.
custom.polygon = {
    {0.5, 0.0, 0}, {0.7, 0.35, 0},
    {1.0, 0.5, 0}, {0.7, 0.65, 0},
    {0.5, 1.0, 0}, {0.3, 0.65, 0},
    {0.0, 0.5, 0}, {0.3, 0.35, 0}
};
```

`add()` rejects non-finite coordinates, and all builders cap the vertex count
at `Internal::MAX_POLYGON_VERTICES` (100000). `contains()` uses the same
half-open edge rule as the scanline rasteriser, so a hit test agrees with the
filled image.

`example/main.cpp` uses exactly this path: the small yellow star is built from
manual `add()` points, and both polygons are used as `Frame::content.shape` and
animated via `Run`. The polygon label is attached directly to its polygon with
`Pixel::Bind`, so it follows the host; the later text `Frame` in the example is
a separate drawable.

### Text

`Pixel::OBJ::Text` wraps a FreeType face and a Fontconfig lookup.

```cpp
Pixel::OBJ::Text text(40, 40, "Hello — UTF-8",
                      Pixel::OBJ::FontPreset::Inter);
text.style.size  = 24;
text.style.color = Color::RGBA_WHITE;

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
multiples of a pixel font's native size to keep the edges sharp. `RGB_*` works
for text too: source alpha `0` is promoted to opaque before glyph coverage is
applied. Use `RGBA_*` only when you want translucency.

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
  code assigns `text.style.size` directly each frame.
- Bundled preset files are tried first (`PIXEL_FONT_DIR`, `PIXEL_FONTS_DIR`,
  relative `fonts/`). If a preset file is missing, DejaVu Sans is used;
  Fontconfig's `FcFontMatch()` is only a last resort. UTF-8 decoding and
  kerning are unchanged.
- UTF-8 is decoded manually (`decodeUTF8`), malformed sequences become `U+FFFD`.
- Kerning and grayscale/mono glyph bitmaps are supported; `blendPixel()`
  composites using source and destination alpha.
- `Text` is non-copyable and non-movable; use `clone()`, allocate it, or keep
  it by reference.
- `Text` uses `sourceOverCoverage()`, which promotes source alpha `0` to `255`
  before applying glyph coverage; `RGB_*` colours therefore render as opaque
  (see [Colors](#colors)).
- Fontconfig is initialised through `FcInit()` inside `findFont()` and released
  by a process-lifetime RAII holder that calls `FcFini()` at exit, so there is
  no Fontconfig leak. FreeType calls are serialized by a process-wide
  recursive mutex, and the default preset is atomic; `Text` can be used from
  several threads.

---

## Colors

### Definition

A Pixel color is a packed `std::uint32_t`. There is no color class and no
`Dezimal` involved. The integer is written `0xAARRGGBB`:

| Bits | Meaning | Range |
|---|---|---|
| `31..24` | alpha `A` | `0..255` |
| `23..16` | red `R` | `0..255` |
| `15..8` | green `G` | `0..255` |
| `7..0` | blue `B` | `0..255` |

This is the same layout as SDL's `SDL_PIXELFORMAT_ARGB8888`. Every `color`
field, `bgColor`, and `std::vector<std::uint32_t> pixels` buffer uses this
representation.

### Named constants

`include/color.hpp` defines `namespace Color` with two constant families:

| Family | Value | Meaning |
|---|---|---|
| `Color::RGB_*` | `0x00RRGGBB` | Legacy form. Its alpha byte is `0`, but Pixel promotes `0` to opaque everywhere, so it renders fully opaque. |
| `Color::RGBA_*` | `0xFFRRGGBB` | Explicit opaque form. The named constants use alpha `255`; use `Color::RGBA()` for other alpha values. |

Examples: `Color::RGB_RED` is `0xFF0000`, `Color::RGBA_RED` is `0xFFFF0000`,
and `Color::RGBA_WHITE` is `0xFFFFFFFF`. Any `Color::*` constant can be used
wherever a packed color integer is expected. Choose the `RGBA_*` spelling when
alpha is part of the contract, even if the named constant itself is opaque.

### The two conversion helpers

There are exactly two helpers that build the packed integer from channels:

```cpp
constexpr std::uint32_t Color::RGB(
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b
);

constexpr std::uint32_t Color::RGBA(
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t a = 255
);
```

`RGBA()` is the definition:

```cpp
(static_cast<std::uint32_t>(a) << 24) |
(static_cast<std::uint32_t>(r) << 16) |
(static_cast<std::uint32_t>(g) << 8) |
static_cast<std::uint32_t>(b)
```

`RGB()` is exactly `RGBA(r, g, b, 255)`. Both are `constexpr` and return
`std::uint32_t`. The parameters are `std::uint8_t`: values are converted, not
clamped, so pass `0..255`.

| Call | Result |
|---|---|
| `Color::RGB(255, 0, 0)` | `0xFFFF0000` (opaque red) |
| `Color::RGBA(255, 0, 0, 128)` | `0x80FF0000` (half-transparent red) |
| `Color::RGB(255, 255, 255)` | `0xFFFFFFFF` |
| `Color::RGB_WHITE` | `0xFFFFFF` (alpha byte `0`) |

`Color::RGB(255, 255, 255)` and `Color::RGB_WHITE` look identical because of
the alpha-`0` rule below; their packed integers are different.

### Choosing RGB or RGBA

| Situation | Use |
|---|---|
| An ordinary opaque color | `Color::RGB_*` or `Color::RGB()` |
| Alpha matters (translucency, SDL `ARGB8888` texture, animation interpolation) | `Color::RGBA_*` or `Color::RGBA()` |
| Legacy `0x00RRGGBB` value | Still accepted; promoted to opaque |

Animation interpolation works on all four bytes independently and clamps each
channel to `0..255`.

### Alpha semantics

Alpha handling is deliberately legacy-compatible:

- Alpha byte `0` means **opaque**, not transparent. Every raster path promotes
  it to `255`: `Text::blendPixel()` via `sourceOverCoverage()`, direct
  `rectangle()`/`setPixel()` writes into `Window::pixels`,
  `TransformedTarget::setPixel()`, and `Screen_::setPixel()` / `getPixel()`.
- Alpha byte `255` is opaque as usual.
- Alpha bytes `1..254` are real translucency on source-over and compositing
  paths. Direct pixel/rectangle writes store the packed value instead of
  blending it with the destination.

Use an alpha in `1..254` only when translucency is intended. The misspelled
legacy constants `Color::RGBADARKRED` / `Color::RGBA_ZURE` remain as
`[[deprecated]]` aliases for `Color::RGBA_DARKRED` / `Color::RGBA_AZURE`.

`Color` is defined in `<color.hpp>` and is available through `<pixel.hpp>`;
include `<color.hpp>` explicitly if you use colors without the rest of Pixel.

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
anonymous struct with `enabled` and suffixed `start*` / `end*` fields where
several components exist; single-value properties use plain `start` / `end`:

```cpp
Pixel::UI::Animation anim;

anim.position.enabled = true;
anim.position.startX  = 40;   anim.position.startY  = 40;
anim.position.endX    = 400;  anim.position.endY    = 300;

anim.size.enabled     = true;
anim.size.startWidth  = 200;  anim.size.startHeight = 60;
anim.size.endWidth    = 300;  anim.size.endHeight   = 100;

anim.rotation.enabled = true;
anim.rotation.startX  = 0;    anim.rotation.startY  = 0;
anim.rotation.startZ  = 0;
anim.rotation.endX    = 0;    anim.rotation.endY    = 0;
anim.rotation.endZ    = 360;

anim.scale.enabled    = true;
anim.scale.startX     = 1;    anim.scale.startY     = 1;
anim.scale.endX       = 2;    anim.scale.endY       = 2;

anim.opacity.enabled  = true;
anim.opacity.start    = 0;    anim.opacity.end      = 1;

anim.color.enabled    = true;
anim.color.start      = Color::RGBA_RED;
anim.color.end        = Color::RGBA_BLUE;
anim.cornerRadius     = {true, 0, 12};   // Dezimal
anim.textSize         = {true, 18, 48}; // unsigned
anim.visibility       = {true, true, false};
anim.enabled          = {true, true, true};

anim.timing.duration = 2000;  // milliseconds
anim.timing.loop     = false;
```

Aggregate initialisation such as `anim.rotation = {true, 0, 0, 0, 0, 0, 360}`
is still valid, but the named fields above show the actual order:
`enabled`, `startX/Y/Z`, then `endX/Y/Z`.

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

For `loop == true`, `startTime_` advances by whole multiples of `duration` at
`t >= 1`, so frame-time overshoot carries into the next cycle instead of
lengthening it. The animation still snaps from the end value back to the start
value at each loop boundary.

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
    LifetimeToken(LifetimeToken&&) noexcept;        // fresh token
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
- Moving an animated object is safe but stops its animation: a move gives the
  destination a **fresh** token, so animations attached before the move see
  their target expire and remove themselves instead of writing to a stale
  address. Move the object first, then attach animations.
- `Window::close()` clears all animations before SDL resources are destroyed.

### Type checking

`src/UI/run.hpp` defines a trait:

```cpp
template<typename T>
struct IsAnimationTarget : std::bool_constant<
    std::is_same_v<T, Frame> ||
    std::is_same_v<T, Button> ||
    std::is_base_of_v<OBJ::Shape, T>
> {};
```

`static_assert(IsAnimationTargetV<T>, ...)` appears in `Run::operator<<`,
`RunTarget`, and `AnimationExecution`. Shape-derived types such as
`OBJ::Polygon` are accepted too. Unsupported types fail at compile time:

```
error: static assertion failed: Pixel::UI::Run supports only Frame, Button, OBJ::Shape and Shape-derived types such as OBJ::Polygon
```

`const` targets are rejected explicitly: `Run::operator<<`,
`RunTarget` and `AnimationExecution` each contain a
`static_assert(!std::is_const_v<T>)`, so `run << std::as_const(frame) << anim`
fails at the documented assertion rather than deep inside `apply()`. Only
animate non-const objects.

### Numeric safety

Rotation, scale and corner radius use `interpolateDecimal()` (decimal
arithmetic) and then pass through `interpolateToFloat()` before assignment;
`opacity` uses the generic `double` `interpolate()` and is clamped back to a
`Dezimal`. Colour channels, integer bounds and the progress value `t` are also
`double`. Every result is converted with explicit clamping:

| Helper | Behavior |
|---|---|
| `finiteOr(v, fallback)` | returns `fallback` for `NaN`/infinity |
| `interpolate(a, b, t)` | `a + (b - a) * t` in `double` (colours/bounds) |
| `interpolateDecimal(a, b, t)` | `a + (b - a) * Dezimal(t)` in `Dezimal`; `t` is the double progress |
| `interpolateToInt` | truncates and clamps to `int` range |
| `interpolateToUnsigned` | rounds and clamps to `0 .. UINT_MAX` |
| `interpolateToFloat` | uses `interpolateDecimal()`, clamps to the `float` range and returns `float` |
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
| `cornerRadius` | `Dezimal` | ✓ | ✓ | ✓ | `Frame::style.cornerRadius`, content radii, `style.cornerRadius`, `bodyCorner[].radius` |
| `textSize` | `unsigned` | ✓ | ✓ | — | `OBJ::Text::style.size`, `Button::text.size` |
| `visibility` | `bool` | ✓ | ✓ | — | `state.visible` |
| `enabled` | `bool` | ✓ | ✓ | — | `state.enabled` |
| `rotation` | `Dezimal` x/y/z | ✓ | ✓ | ✓ | `Pixel::Rotation` |
| `scale` | `Dezimal` x/y | ✓ | ✓ | ✓ | `Pixel::Scale` |
| `opacity` | `Dezimal` 0..1 | ✓ | ✓ | ✓ | `Dezimal opacity` |

Property nuances:

- For `Shape`, negative `position` start/end values are clamped to `0` before
  interpolation (`Shape::x/y` are `unsigned`), so a path from `-100` to `100`
  actually starts at `0`.
- For `Button`, `color` updates only `style.color` (the fill). The label keeps
  its own `text.style.color`; on a `Frame`, `color` updates an explicitly assigned
  `content.text`, but not a `Button`'s internal label.
- For `Frame`, `cornerRadius` drives the rounded-corner rasterisation and is
  propagated to the content radii; see [Frame](#frame). On `Button`, only
  `style.cornerRadius` is written, which matters only when `style.rounded` is
  enabled.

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
    Dezimal opacity = 1;        // 0 = invisible, 1 = fully opaque
    Dezimal pivotX = 0;
    Dezimal pivotY = 0;
    std::uint32_t background = 0xFF000000u;  // legacy field, no longer used for blending

    bool active() const;
    void apply(float x, float y, float& outX, float& outY) const;
    void apply(const Dezimal& x, const Dezimal& y,
               Dezimal& outX, Dezimal& outY) const;
    bool applyInverse(float x, float y, float& outX, float& outY) const;
};
```

`active()` is true when `rotation.z != 0`, a scale factor differs from `1`, or
opacity differs from `1`. Only then does the adapter take the slower path.

`apply()` scales around the pivot first, then rotates by `rotation.z`:

```
out = pivot + rotate(scale * (point - pivot), rotation.z)
```

`rotation.x` and `rotation.y` are stored but reserved for a future 3D path;
they do not affect the 2D buffer today. The `Dezimal` rotation is converted
with `toDouble()` and multiplied by `DEG_TO_RAD` before `std::sin` / `std::cos`
run in `double`; the `PI` constants remain part of the `Dezimal` API. The
`float` `apply()` overload only converts its inputs and outputs.

### How pivots are chosen

| Source | Pivot |
|---|---|
| `Frame` | centre of `frame.geometry` |
| `Button` | centre of `button.geometry` |
| `Shape` with `polygon` vertices | centroid of the vertices mapped into `x/y/width/height` |
| `Shape` with `bodyCorner` | centroid of the `bodyCorner` points |
| `Shape` without vertices | centre of `x/y/width/height` |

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
  never sampled. The affine coefficients and destination bounds are resolved once
  per `flush()` in `double` (including `trig()`), then converted to `float` for
  the row setup. Row bounds and `lround` of the row start happen once per row;
  the inner loop is integer-only. Blending uses integer arithmetic; opaque targets use cached
  256-entry lookup tables per channel. There is no per-pixel floating-point
  division and no polygon clipping.
- **Pure-opacity fast path.** With no rotation and scale `1`, `flush()` skips the
  bilinear walker entirely: each touched premultiplied pixel stays at its
  original coordinate, is unpremultiplied and blended once over the real
  destination; fully transparent pixels are skipped.
- **Two-stage compositing.** `setPixel()` already applies `transform.opacity`
  and composites into the source buffer with `sourceOver()`. `flush()` then
  blends the sampled result over the real target with `blendOverOpaque()` when
  the destination is opaque and `sourceOver()` otherwise. Overlapping
  primitives in one transformed draw are therefore blended in source space
  first, then the combined result is blended once over the window. Nesting
  adapters adds another full-size buffer and another resample pass.
- **Background reads.** `getPixel()` returns an already painted source pixel
  (for example a button body under its label) when its stored value is
  non-zero, and otherwise returns transparent `0`. It always returns `true`,
  because primitives such as `OBJ::rounded()` and `OBJ::circle()` treat a
  `false` read as fatal. This lets `flush()` composite once over the *real*
  destination pixel instead of blending against a synthetic background first.
  With an inactive transform it delegates to the target, so the target's own
  return value applies. The legacy `Transform::background` field is kept but
  no longer used for blending.
- **Premultiplied resampling.** The four neighbouring texels are premultiplied
  before bilinear interpolation and unpremultiplied afterwards, so translucent
  edges no longer acquire dark halos from interpolating straight-alpha RGB.
- **Alpha 0 is opaque here.** `setPixel()` promotes a source alpha byte of `0`
  to `255` before applying `opacity`, matching the library's `RGB_*`
  convention (see [Colors](#colors)).
- **Extreme transform values can throw.** `Dezimal` fields cannot hold
  NaN/infinity: such a float is rejected at construction. Very large values can
  still throw when converted to float in `flush()`/`setPixel()`, so keep
  transform fields in a sane range.

`Frame::draw()` and `Button::draw()` create the adapter internally, so simply
animating their `rotation` / `scale` / `opacity` is enough. For raw shapes, use
`OBJ::draw(screen, shape, type)`.

### Example

```cpp
Pixel::OBJ::Shape shape;
shape.bounds.x = 40; shape.bounds.y = 40;
shape.bounds.width = 100; shape.bounds.height = 40;
shape.style.color = Color::RGBA_RED;

shape.motion.rotation.z = 30.0f;   // 30 degrees around its centre
shape.motion.scale.x = 1.5f;       // stretch horizontally
shape.motion.opacity = 0.6f;       // 60 % alpha over the background

Pixel::OBJ::draw(window, shape, Pixel::OBJ::ShapeType::rectangle);
```

### Limitations of the current mapper

- The source buffer is as large as the target. Each active adapter acquires one
  full-size buffer (buffers are pooled and reused, so actual allocations are
  amortised) even if only a few pixels are touched; indexing stays trivial.
- Edge softness comes from the primitive's own antialiasing in source space;
  bilinear resampling smooths the result but does not add multisampling in
  destination space.
- `Button` hit-testing maps the mouse through `Transform::applyInverse()`, so
  rotation and scale are respected. `Frame` has no own hit-testing; its content
  button handles input. Singular transforms (scale near zero) are ignored.
- Transforms are applied per draw call, not as a persistent layer. Drawing
  several shapes with the same transform means several adapter passes, each
  with its own resampling walk.
- Extremely small scale factors (near zero) are clamped internally to avoid
  dividing by zero.

---

## Render pipeline

`Window::render()` first checks the retained-mode cache. If the scene is
unchanged it jumps directly to the present step; otherwise it runs in this
order:

1. `clear()` erases the rectangle covered by the **previous** frame and pushes
   it into `uploads_`.
2. Every registered `Drawable::draw()` writes into the internal buffer,
   including attached children drawn by their parent. `setPixel()` records new
   pixels in `drawn_` and `newUpload_` only when the colour actually changes.
3. `newUpload_` is pushed into `uploads_` as its own rectangle.
4. One `SDL_UpdateTexture()` call is issued per rectangle in `uploads_`, then
   the internal texture rectangle is copied to the current output rectangle and
   presented. `uploads_` and `newUpload_` are cleared; `drawn_` survives until
   the next `clear()`.

The erased old area and the newly drawn area are kept as **separate**
rectangles. The space between two positions of a moving object is therefore
never uploaded. The first frame, a resize, a scale change and every `bgColor`
change use one full-frame rectangle because the texture contents are unknown at
that point. Writing directly to the public `Window::pixels` vector bypasses
this tracking and will not produce an upload; call `window.invalidate()` after
such writes.

```
[cache hit?] → present cached texture only
clear(drawn_) → uploads_ += old rect; drawn_.reset()
Drawable::draw(Window&, effectiveScale)
   ├─ [Transform active?] → TransformedTarget<Window>
   │                          └─ maps pixels + composites opacity
   ├─ OBJ::rectangle()   → setPixel()
   ├─ OBJ::circle()      → setPixel() / blendPixel()
   ├─ OBJ::rounded()     ┐
   ├─ OBJ::polygon()     ┴→ shared scanline rasteriser
   │                       → fillPolygon() + line() or 4×4 coverage
   └─ Text::draw()       → cached FreeType mask → blendPixel()
uploads_ += newUpload_
SDL_UpdateTexture() once per rect
   → SDL_RenderCopy(internal rect → output rect) → SDL_RenderPresent()
```

Drawing primitives write through `Target::setPixel()`, so the same code works
with `Window` and `_Screen::Screen_`. At render scale `1` the source and output
rectangles are identical; above `1` SDL's linear filter downsamples the
internal image. `resolveToOutput()` provides the equivalent area-average
downsample for CPU-only tests and hosts.

The example loop paces this work to 60 frames/s with
`std::chrono::steady_clock` and `std::this_thread::sleep_for` (a fixed
`1000000 / 60` µs step, not a truncated 16 ms); VSync is deliberately not
requested because its behaviour is driver-dependent. The shell's embedded
`sh(window)` loop uses the same fixed step.

---

## Framebuffer backend

`_Screen::Screen_` in `src/IO/screen.hpp` is an alternative target:

```cpp
Pixel::Screen screen;
if (!screen.init()) return 1;

screen.clear(Color::RGBA_BLACK);
OBJ::rectangle(screen, shape);
Pixel::IO::render(screen);  // draws queued 1x1 pixels; see note
```

> **`Pixel::IO::render()` draws the queued pixels.** `addPixel()` now stores a
> 1×1 rectangle with the requested colour, the `objects` vector is `inline`,
> and extent checks use 64-bit arithmetic so an out-of-range rectangle is
> rejected rather than wrapped onto the visible area. `OBJ::Help` provides a
> second inline queue; see [Core namespaces](#core-namespaces).

`Init::FrameBuffer` opens `/dev/fb0`, reads `fb_var_screeninfo` and
`fb_fix_screeninfo`, validates dimensions and channel bitfields, and `mmap()`s
the device. `setPixel()` converts RGBA to the framebuffer's channel layout and
promotes alpha `0` to `0xFF`, like the `RGB_*` constants. `getPixel()` decodes
the framebuffer's `transp` field (promoting decoded alpha `0` to `0xFF`) and
returns `0xAARRGGBB`. `setPixel()`, `getPixel()` and `clear()` all honour
`xoffset` / `yoffset` and bounds-check the visible area. Packed pixels are
assembled and extracted byte-by-byte from the reported bit offsets, so the
path does not depend on host endianness. `src/IO/screen.hpp` still includes
`<linux/fb.h>` and opens `/dev/fb0` unconditionally, so this backend is
Linux-specific.

### Supersampling

`Pixel::Screen` supports the same `Dezimal` render scale as `Window`:

```cpp
Pixel::Screen screen;
screen.setRenderScale(Dezimal("2")); // before init(): pending; after init(): live
if (!screen.init()) return 1;

screen.clear(Color::RGBA_BLACK);
OBJ::rectangle(screen, shape);
screen.present(); // downsample internal buffer onto /dev/fb0
```

At scale `1` (default) `setPixel()` / `clear()` / `getPixel()` write and read the
framebuffer directly, and `present()` is a successful no-op. At other scales
`width` / `height` are the internal resolution, while `outputWidth()` /
`outputHeight()` stay the framebuffer size. Drawing writes into the internal
buffer and marks it dirty; `present()` averages each internal block onto one
output pixel and skips the work when nothing changed. `invalidate()`,
`resolveToOutput()` and `getOutputPixel()` expose the same state for tests and
CPU-only hosts. The Pixel-Control values `renderScale` (read/write),
`outputWidth`, `outputHeight` and `dirty` are available on `screen.N`.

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
with an even, clock-driven 50% duty cycle. The `settings` button opens an in-buffer overlay
with theme, font-size and blink-speed options; no second SDL window or platform
widget is created. Scrollback is handled by `Pixel::IO` and works with the
mouse wheel, PageUp/PageDown, Home and End.

### Structured API

`Pixel` stays the first level; the second level (`OBJ`, `UI`, `IO`, `Bind`,
`Control`, `Shell`) is the category level. Below it, related functions are put
into small structs so completion shows a handful of groups instead of one long
flat list. This layer is additive: every old free function still works.

```cpp
Pixel::OBJ::Shape::Draw::rectangle(target, shape);
Pixel::OBJ::Shape::Circle::initialize(shape);
Pixel::OBJ::Shape::Polygon::regular(shape, 6);
Pixel::OBJ::Shape::Rendering::setAntialiasing(shape, true);
Pixel::OBJ::Shape::Rendering::setResizeSmoothly(shape, false);
Pixel::OBJ::Text::Font::family(Pixel::OBJ::FontPreset::Inter);
Pixel::OBJ::Text::Rendering::setResizeSmoothly(text, true);

_Screen::Screen_::View::outputSize(screen);
_Screen::Screen_::Pixels::set(screen, 1, 1, 0xFFFFFFFFu);

Pixel::IO::Text::String::trim("  hi  ");
Pixel::IO::Text::Lines::split("a\nb");
Pixel::IO::Input::Decode::text("x");
Pixel::IO::Input::Edit::backspace(input);

Pixel::UI::Window::View::setRenderScale(window, 2);
Pixel::UI::Window::View::outputSize(window);
Pixel::UI::Frame::View::setVisible(frame, true);
Pixel::UI::Button::Rendering::setAntialiasing(button, true);
Pixel::UI::Animation::Factory::blink(400, on, off);
Pixel::Bind::Graph::Attach::link(parent, child);
auto targets = Pixel::Control::Bus::Discovery::targets();
auto width = Pixel::Control::Bus::Typed<int>::get(
    targets.front().path, "window.1.width"
);

Pixel::Shell::Entry::Streams::run(std::cin, std::cout);
Pixel::Shell::Commands::Display::cls(session);
Pixel::Shell::Cursor::Blink::animation();

Pixel::Shell::Types::Session session;
Pixel::Shell::Runtime::Streams::flush(session, std::cout);
Pixel::Shell::Execution::run(session, "pwd");
Pixel::Shell::Syntax::Lexer::run("echo hi");
Pixel::Shell::Syntax::Parse::run("echo hi");
Pixel::Shell::Manual::page("files");
Pixel::Shell::View::Theme::dark();
Pixel::Shell::View::Draw::fillRect(target, 0, 0, 10, 10, color);
Pixel::Shell::View::Layout::textWidth(text, "hello");
Pixel::Shell::View::Create::make(session);
Pixel::Shell::Session::Submit::run(session, "pwd");
Pixel::Shell::ShellView::Presentation::drawTo(view, target);
Pixel::Shell::ShellView::Interaction::insert(view, "exit");
```

The group definitions live in `src/structured_api.hpp` plus the small nested
declarations in `Shape`, `OBJ::Text`, `Window`, `Frame`, `Button`, `Screen_`,
`Session`, `ShellView`, `Animation` and `Shell`.
`pixel_structured_api_test` covers the grouped entry points. VSCode uses
`CMAKE_EXPORT_COMPILE_COMMANDS`, `.vscode/c_cpp_properties.json` and
`.vscode/settings.json` so IntelliSense reads the real compile flags instead of
offering word-based guesses. Keep only one C++ completion provider active
(Microsoft C/C++ **or** clangd), otherwise both will suggest duplicates.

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
Pixel::Shell::_sh();               // no-argument framebuffer/TTY shell

// Select the target explicitly. The enum is Shell-only; there is no
// lowercase Pixel::shell namespace.
Pixel::Shell::_sh(Pixel::Shell::ShellMode::FRAMEBUFFER); // /dev/fb0
Pixel::Shell::_sh(Pixel::Shell::ShellMode::STREAMS);     // std::cin/std::cout

std::istringstream in("echo ready\nexit\n");
std::ostringstream out;
Pixel::Shell::Entry::Streams::run(in, out); // command line, no framebuffer
```

`FRAMEBUFFER` means the existing **fullscreen** target (`Screen_` / `/dev/fb0`).
It does not create or change the SDL `Window` that `sh()` uses. `STREAMS`
runs a line-oriented `Session` over the supplied streams: one command per line,
output written once to the `std::ostream`, no `SDL_Window`, no `/dev/fb0` and no
raw terminal. The stream prompt shows the current working directory, so `pwd`,
`cd`, `cls` and `clear` behave like a normal command line. `cls` / `clear` write
`ESC [ 2 J ESC [ H` to the `std::ostream` to clear the visible screen as well as
the internal scrollback.

`Session::submit()` still returns `SubmitResult` for existing callers, but it
drops the clear flag. Use the canonical grouped path when you also need the
clear flag:

```cpp
Pixel::Shell::SubmitOutcome outcome =
    Pixel::Shell::Execution::run(session, "cls", false);
// or: session.submitDetailed("cls", false);
// or: Pixel::Shell::Session::Submit::run(session, "cls", false);
if (outcome.clearOutput)
    renderClearAndRepaintPrompt();
```

| Function | Target | Return | Owns the loop? |
|---|---|---|---|
| `Pixel::Shell::sh(window)` | SDL `Window` | `true` when the shell session ended normally | Yes |
| `Pixel::Shell::_sh(screen)` | framebuffer `Screen_` | `false` only if `screen.init()` fails | Yes |
| `Pixel::Shell::_sh(screen, mode)` | `Screen_` or streams | mode-dependent | Yes |
| `Pixel::Shell::_sh(mode)` | singleton `Screen_` or `std::cin`/`std::cout` | mode-dependent | Yes |
| `Pixel::Shell::_sh(in, out, mode = STREAMS)` | given streams (mode is ignored) | `true` after EOF/`exit` | Yes |
| `Pixel::Shell::_sh()` | singleton `Screen_` | same as `_sh(screen)` | Yes |
| `Pixel::Shell::sh()` | auto | desktop when a display exists, otherwise `_sh()` | Yes |
| `Pixel::Shell::shellScreen()` | singleton `Screen_` | reference | No |

`sh(window)` starts SDL text input, registers a `Pixel::Shell::ShellView` as a
`Drawable`, runs `window.update()` / `window.render()` at 60 fps with a fixed
`std::chrono::steady_clock` step and `std::this_thread::sleep_for`, and removes
the view on exit. The no-argument `sh()` creates its
own **900×490** window. `_sh(screen)` initialises the framebuffer, enables raw
stdin when stdin is a TTY, renders into `screen`, and restores the terminal on
return. None of these window/framebuffer paths were changed by the stream-mode
addition.

For a custom frame loop, keep the pieces separate:

```cpp
Pixel::UI::Window window(800, 500);
if (!window.create())
    return EXIT_FAILURE;

Pixel::Shell::Session session;
Pixel::Shell::ShellView view(session);

window.addObject(&view);   // SDL events become Pixel::IO::InputEvents in onEvent()
view.startInput();         // safe: no-op until SDL video is initialised

constexpr auto frameTime = std::chrono::microseconds(1000000 / 60);
auto nextFrame = std::chrono::steady_clock::now();

while (window.state.running && !session.state.done) {
    window.update();
    window.render();
    nextFrame += frameTime;
    const auto now = std::chrono::steady_clock::now();
    if (nextFrame > now)
        std::this_thread::sleep_for(nextFrame - now);
    else
        nextFrame = now;
}

view.stopInput();
window.removeObject(&view);
```

This loop needs `<chrono>` and `<thread>`. `ShellView` must outlive its
registration in `window.scene.objects`. Skipping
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
history, Ctrl-S toggles the settings overlay, and Ctrl-C exits. On a real TTY,
`RawTerminal` clears the `IXON` input flag so Ctrl-S reaches the decoder instead
of being swallowed by software flow control. `help syntax` documents chains,
`help ui` documents the embedded view, and `help io` lists the scroll helpers.

Topics: `start`, `syntax`, `bash`, `powershell`, `files`, `text`, `processes`,
`system`, `network`, `git`, `scripts`, `io`, `ui`, `control`, `security`,
`examples`, `commands`, `troubleshooting`.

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

When every stage is a real command (or `echo`, `true` or `false`), the whole
pipeline is handed to one `/bin/sh -c` so the kernel wires real pipes; stderr is
merged into stdout. A pipeline containing a Pixel-only builtin such as `help`,
`cls` or `pixel` runs in-process stage by stage, buffering each stage's output
as the next stage's input.

Builtins: `echo` / `Write-Output` / `Write-Host`, `cd` / `Set-Location`, `pwd`
/ `Get-Location`, `clear` / `cls` / `Clear-Host`, `help` / `Get-Help` / `man`,
`set`, `exit` / `quit`, the boolean helpers `true` / `false`, and `pixel` /
`control` (the Pixel-Control-Plane client; see `help control`). `cd` only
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
| `shell_lexer.hpp` | tokens, strings, word-start comments, PowerShell names, operators, source offsets; `&&` and `||` are single operators and `;` is a separator token |
| `shell_parser.hpp` | `Word` offsets / quoted flags, assignments, pipelines, `if () {}`, `else`, statements separated by newlines or `;`, and `&&`/`||` chain statements |
| `shell_interpreter.hpp` | values, expressions, builtins, short-circuit chain execution, `/bin/sh -c` execution, aliases, environment, history |
| `help.hpp` | topic help, command reference and full-text search |
| `shell_view.hpp` | `Pixel::Shell::ShellView` with pooled `OBJ::Text` lines, scroll offset, themed chrome, `InputEvent`/SDL bridge, settings button and `Pixel::Animation` cursor |
| `shell.hpp` | `sh()` / `_sh()` entry points under `Pixel::Shell`, TTY helpers |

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
echo one; echo two
echo ready > status.txt
cat missing.txt 2>&1
help all
exit
```

Variables are case sensitive; a leading `$` is stripped for storage and Pixel
variables are exported to child commands. Expression operators are `+ - * /`,
`== != < <= > >=`, `&& || !` and parentheses. Newlines and `;` are Pixel
statement separators, just like `&&` and `||`; the lexer/parser consumes them
before a command source reaches `/bin/sh`. Redirection (`>`, `>>`, `<`),
command substitution (`$(...)`, backticks) and globs stay in the original
command source and are handled by `/bin/sh -c`. POSIX compound syntax such as
`for`, `while` or `case` therefore belongs in a script file or an explicit
`sh -c '...'` command. A failed command adds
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

The last case is handled by `ExecutionResult::clearOutput` and surfaced to
callers by `Session::submitDetailed()` (or as an ANSI clear by the stream
shell): `cls` clears both the already printed scrollback and output that earlier
chain links queued in the same submission. `exit` also stops a chain
immediately.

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

Every non-empty line that parses completely is appended to `Session::history`:
an unterminated quote, an open `if` block (`NeedMore`) or a parse error is not
recorded. `historyPosition` is then set to the end. `Session::historyBack()` and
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
restores the terminal when the shell exits. While raw mode is active it clears
`IXON`, so `0x13` is delivered as `CtrlS` instead of pausing output.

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
// event.identity.code == Pixel::IO::KeyCode::Up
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

`RawTerminal` clears the `IXON` input flag while raw mode is active, so byte
`0x13` arrives as `CtrlS` instead of pausing the terminal; the original termios
state is restored by RAII.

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

### Pixel-Control-Plane

**Pixel-Control-Plane** is the universal control layer for Pixel programs. It
answers one requirement: every Pixel program, window, screen, shell session and
view must be inspectable and manipulable from **any** Pixel shell, including a
shell running in a different process. It is declared in `src/IO/control.hpp`,
included by `pixel.hpp`, and exposed to the shell by the `pixel` builtin
(`control` is an alias).

#### Design

Each process owns one in-process `Pixel::Control::Registry`. Core Pixel objects
register themselves in that registry when they are constructed and remove
themselves in their destructors. A single Unix-domain socket per process serves
the registry to external clients. The shell does not read arbitrary memory and
does not use `ptrace`; it only sees fields and actions that objects explicitly
publish.

```text
Pixel program A                    Pixel Shell in process B
----------------                    ------------------------
Registry                           Shell::Session
  window.1                           pixel targets
  screen.1                          pixel attach <pid|name|path>
  session.1                         pixel info / objects / fields
  shellview.1                       pixel get / set / call / logs
  counter.1                         pixel raw <protocol request>
      |                                     |
  socket 0600  <------ line protocol ------> client
```

The chosen transport is **separate processes over IPC**, not shared headers
alone. Every shell can attach to any process running as the same user, whether
that process is a full `Pixel::Shell::sh()` application, a headless session, a
framebuffer program or a custom C++ tool that includes `pixel.hpp`.

#### Automatically registered objects

| Object id | Source | Example fields | Example actions |
|---|---|---|---|
| `window.N` | `Pixel::UI::Window` constructor | `name` (rw), `width` / `height` (rw: read internal render size, write output size via `setSize()`), `outputWidth`, `outputHeight`, `renderScale` (rw), `bgColor` (rw), `initialized`, `running` (rw), `mouseX`, `mouseY`, `objects`, `animations`, `frames` | `close`, `pixel <x> <y>` |
| `screen.N` | `_Screen::Screen_` constructor | `width`, `height`, `outputWidth`, `outputHeight`, `renderScale` (rw), `bitsPerPixel`, `initialized`, `isDISPLAY_TTY`, `dirty`, `frames` | `init` |
| `session.N` | `Shell::Session` constructor | `input` (rw), `workingDirectory`, `pending`, `continuing`, `done` (rw), `historySize`, `outputLines`, `target` | `submit <line>`, `variable <name> [value]` |
| `shellview.N` | `Shell::ShellView` constructor | `input` (rw), `settingsOpen` (rw), `fontSize` (rw), `blinkDuration` (rw), `scrollOffset` (rw), `palette` | `submit`, `settings`, `top`, `bottom` |

`N` is a single, process-wide sequence shared by **all** registered object
types, so the first window can be `window.2` if a `session.1` or `screen.1` was
registered first. Do not hard-code ids: call `pixel objects` or `pixel info`
and use the ids from the response. Registry callbacks are copied under the
registry mutex and executed outside it, so an action may safely log, call
another field or touch its own object without deadlocking.

User C++ members are **not** auto-discovered: C++ has no runtime reflection.
They become visible through explicit `expose()` and `action()` calls.

#### Shell builtin reference

| Command | Meaning |
|---|---|
| `pixel targets` / `pixel ls` | discover reachable Pixel processes by pinging their sockets |
| `pixel attach <name\|pid\|path>` | remember one target for the current `Session` |
| `pixel detach` | clear the attached target |
| `pixel status` | show the attached target's name and socket path |
| `pixel info` | process name, pid, object count and object list |
| `pixel objects` | registered object ids and types |
| `pixel fields [id]` | fields (`rw`/`ro`) and actions; omit `id` for all objects |
| `pixel get <object.field>` | read a registered field |
| `pixel set <object.field> <value>` | write a registered field and print the stored value |
| `pixel call <object.action> [args ...]` | invoke a registered action |
| `pixel logs [count]` | last `count` control log lines, default 20 |
| `pixel raw <REQUEST ...>` | send a protocol line verbatim |
| `pixel help` | print the usage line |

A failed control request makes the builtin's `ExecutionResult` unsuccessful, so
it participates in normal Pixel chains:

```text
pixel get missing.field || echo recovered
pixel attach My Program && pixel info
false && pixel targets || echo skipped
```

`Session` publishes a `target` control field with the attached target's name;
the socket path itself is private. Use `pixel status` to see name and socket
path.

#### Examples

```text
pixel targets
pixel attach 4242
pixel info
pixel objects
pixel fields session.1
pixel get session.1.input
pixel set session.1.input "echo from another process"
pixel call session.1.submit echo from another process
pixel call window.1.close
pixel logs 50
pixel detach
```

Values and action arguments are percent-encoded on the wire. A quoted value such
as `hello world` becomes `hello%20world` in the protocol response and is decoded
before the field setter or action receives it. `pixel raw` expects encoded
values if they contain spaces.

#### Wire protocol

One request per connection, newline-terminated; every response ends with `END`.
Commands are uppercase and values are percent-encoded:

| Request | Response lines |
|---|---|
| `PING` | `PONG <encoded name> <pid>` |
| `INFO` | `PROCESS <encoded name> <pid>`, `OBJECTS <count>`, `OBJECT <id> <type> ...` |
| `OBJECTS` | `OBJECT <id> <type>` |
| `FIELDS [id]` | `FIELD <id> <name> rw\|ro`, `ACTION <id> <name>` |
| `GET <ref>` | `VALUE <ref> <encoded value>` |
| `SET <ref> <value>` | `VALUE <ref> <encoded value>` |
| `CALL <ref> [args]` | `OK <ref> <encoded result>` |
| `LOGS [count]` | `LOG <encoded line>` |
| unknown | `ERROR ...` |

Errors are carried by the `ERROR` line itself, not by value prefixes, so a
field or action may legitimately return text starting with `error:`.

The client in `Pixel::Control::request(path, line)` has a one-second connect and
response timeout. `discoverTargets()` pings every `pixel-*.sock` in the control
directory and skips stale or foreign sockets.

#### Exposing a custom program

```cpp
#include <pixel.hpp>

int main() {
    int value = 0;
    const std::string id = Pixel::Control::registry().add("counter");

    Pixel::Control::registry().expose(
        id, "value",
        [&value] { return std::to_string(value); },
        [&value](const std::string& text) {
            value = std::stoi(text);
            return true;
        }
    );
    Pixel::Control::registry().action(
        id, "increment",
        [&value](const std::vector<std::string>&) {
            return std::to_string(++value);
        }
    );

    Pixel::Control::registry().setProcessName("My Pixel Program");
    Pixel::Control::registry().log("counter ready");

    // Any normal Pixel window/session/shell loop can run here. The control
    // socket is started automatically by the first registry() call.
}
```

From another Pixel shell:

```text
pixel attach "My Pixel Program"
pixel call counter.1.increment
pixel get counter.1.value
pixel set counter.1.value 41
pixel logs
```

`Pixel::Control::log(line)` appends to the bounded 200-line per-process control
log. `registry().remove(id)` unregisters an object; core classes do this in
their destructors.

#### Paths, security and lifecycle

- Preferred socket: `$XDG_RUNTIME_DIR/pixel/pixel-<pid>.sock`, directory mode `0700`.
- Fallback: `/tmp/pixel-<uid>/pixel-<pid>.sock`, also mode `0700`. Under Flatpak
  this `/tmp` is sandbox-private, so host processes outside the sandbox cannot
  attach; use an XDG runtime directory visible to both processes when needed.
- The socket itself is mode `0600`, and the server checks `SO_PEERCRED` to reject
  peers with a different UID.
- Actions run with the target process's privileges. Exposing an action is an
  explicit design decision: only publish operations safe for every process with
  the same UID. See `help security`.
- The server thread is started by the first `registry()` call and retried if
  startup fails. It polls in short slices, handles one request per connection,
  and `stop()` signals and joins it before closing the socket. It is stopped
  and unlinked when the process' static `Server` is destroyed.
- Callbacks are copied under the registry mutex and run outside it. Each
  registered object has an in-flight counter, so `remove()` waits for running
  callbacks and a destroyed object is never dereferenced by the server thread.
- Object fields are explicit rather than derived from C++ layout; there is no
  arbitrary memory access and no dependency on debug symbols.

#### Validation

`pixel_shell_test` covers the registry, `pixel targets`, `attach`, `status`,
`info`, `objects`, `fields`, `get`, `set`, `call`, `logs`, `raw`, failure
propagation into `&&`, percent-encoded arguments, the auto-registered core
objects, and a real second process launched with `/proc/self/exe`. The child
registers its own `Window` and `Session`; the parent shell attaches by pid,
reads identity and logs, writes `Session::input`, renames the child `Window`,
then detaches and terminates the child cleanly.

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
switched between `palette.semantic.cursorOn` and `palette.semantic.cursorOff` on a steady-clock
50% duty cycle. `Pixel::Shell::makeCursorBlinkAnimation()` remains as a helper
for custom `Pixel::UI::Animation` effects.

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
| Tokenize one `if`-block | 0.6 µs | 0.6 µs | 0.6 µs |
| Tokenize + parse one `if`-block | 1.6 µs | 1.5 µs | 1.6 µs |
| Execute one `if`-block with builtins | 9.3 µs | 9.2 µs | 9.4 µs |
| Execute `help commands` | 9.3 µs | 9.3 µs | 9.4 µs |
| Execute real `/bin/echo bench` | 921.9 µs | 906.1 µs | 922.3 µs |
| Execute real `printf ... | grep` pipeline | 1285.0 µs | 1277.8 µs | 1294.4 µs |
| Draw shell view, 800×500, themed | 413.2 µs | 406.0 µs | 421.6 µs |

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
`Pixel::IO` byte decoding (`ESC [ A/B`, `ESC O A/B`, `ESC [ 5~/6~` and
`ESC O 5~/6~` page keys, Home/End, Enter, Backspace, Ctrl-C/S, UTF-8), injected
decoder events reaching
`ShellView::onInput()` and writing history into `Session::input`, history recall
through real SDL `Window::update()` events, Pixel-Control-Plane registry fields
and actions, socket protocol commands, error short-circuiting, a real second
process attached over IPC, exit handling, the `Pixel::IO` scroll helpers,
`Pixel::Animation` cursor, SDL wheel/PageDown events, view rendering, window
registration and the no-argument plus screen entry-point signatures.


---

## Performance and system internals

All numbers in this section come from a **representative recorded run** of the
current tree, not from estimates. The benchmark sources live in `benchmark/`
and are built by the optional `PIXEL_BUILD_BENCHMARKS` CMake targets. The tables
show what those commands printed on the machine below; absolute values shift
between runs and builds, so rerun them for current numbers.

### Measurement setup

| Item | Value |
|---|---|
| Date | 2026-11-30 |
| CPU | Intel(R) Core(TM) i9-10900F @ 2.80 GHz, 10 cores / 20 threads |
| OS / arch | Linux, x86_64, little endian |
| Compiler | `/usr/bin/c++` = GCC 13.3.0 |
| CMake | 3.28.3, Ninja |
| Compile flags | `-O3 -DNDEBUG -std=c++20` |
| Libraries | SDL2 2.30.0, FreeType 26.1.20, Fontconfig 2.15.0 |
| Buffer | 800 × 600 ARGB8888 = **1,920,000 bytes** per target |

Each benchmark prints the median of 5 independent timing runs plus the minimum
and maximum of those runs; that is the `PixelBench::bench()` default, but
`benchmark/shell_bench.cpp` explicitly uses 3 samples for the process rows and
`benchCold()` runs the first-draw text rows without warm-up. A checksum over
every 997th pixel is added to a sink so the compiler cannot remove the drawing
work. The window benchmarks set `Window::initialized = true` and leave
`texture == nullptr`, but they only mutate bookkeeping fields: the retained-mode
early-out in `Window::render()` returns before `clear()` and the raster pass, so
those rows measure **the cache check only**, not dirty-rect clearing or uploads.
The frame benchmark has both a cached and an animated row (the latter forces
`Drawable::invalidate()`). Text uses the bundled `Inter` font and a 20-codepoint UTF-8 string
(`Hello Pixel -- UTF-8`).

### Measured results, Release (`-O3`)

All times are per operation; lower is better.

| Operation | Median | Range of the 5 runs | What is measured |
|---|---:|---:|---|
| `buffer clear 800x600` | 45.8 µs | 45.2–47.1 µs | `std::fill` of the whole 1,920,000-byte buffer |
| `rectangle 200x200 opaque` | 65.6 µs | 64.5–67.7 µs | clear + filled `OBJ::rectangle()` |
| `circle 100x100 smooth=false` | 559.8 µs | 553.7–563.6 µs | clear + hard 360-point polygon fill and outline |
| `circle 100x100 smooth=true filled` | 908.4 µs | 894.5–919.8 µs | clear + 4×4 supersampled coverage |
| `circle 100x100 smooth=true outline` | 588.8 µs | 587.4–597.1 µs | clear + edge-bucketed 4×4 outline |
| `transform rotate45 scale1.5` | 1760.0 µs | 1751.3–1771.0 µs | clear + transformed 200×200 rectangle |
| `transform opacity0.5` | 1311.7 µs | 1302.8–1319.7 µs | clear + transformed 200×200 rectangle at 50 % opacity |
| `text first draw, size 18` | 390.0 µs | 367.9–414.5 µs | first draw with an empty glyph cache |
| `text cached draw, size 18` | 57.4 µs | 56.9–58.6 µs | repeated draw with cached masks/kerning |
| `text first draw, size 48` | 411.8 µs | 406.0–447.0 µs | first draw with an empty glyph cache |
| `text cached draw, size 48` | 99.9 µs | 99.1–101.0 µs | repeated draw with cached masks/kerning |
| `window clear 200x200 dirty` | 0.2 µs | 0.2–0.2 µs | retained-mode cache check only; no erase or upload list |
| `window clear full 800x600` | 0.1 µs | 0.1–0.2 µs | retained-mode cache check only; no erase or upload list |
| `window move 1px (two rects)` | 0.2 µs | 0.2–0.3 µs | retained-mode cache check only; no rect work |
| `example-like frame, CPU draw+upload-list` | **0.2 µs** | 0.2–0.2 µs | unchanged scene: cache check only, no rasterisation or upload list |
| `example-like frame, animated redraw` | **3120.8 µs** | 3114.4–3157.0 µs | `Drawable::invalidate()` forces three transformed draws + two texts + one smooth circle |


The full-frame benchmark uses fixed mid-animation values so it is
deterministic: a 22.5°/1.25×/0.85-opacity text frame, a 30°/1.3×/0.8-opacity
rounded smooth button with a label, and a 45°/1.5×/0.7-opacity smooth filled
circle. At 60 fps the frame budget is 16.667 ms; the animated CPU work is
**3.121 ms, i.e. 18.7 % of that budget**, while a cached static frame costs
**0.2 µs**. Before the decimal hot-path rewrite the animated frame took 8.627
ms, so that rewrite is about **2.75× the FPS (+175 %)**; the retained-mode cache
makes an unchanged static frame roughly **15,000× cheaper** than the former
always-draw path. All three measurements have the identical pixel checksum.
GPU presentation and SDL event handling are excluded; the cache fast path still
presents the existing texture when SDL is active.

### Why it behaves this way

#### Frame pacing

`example/main.cpp` measures each frame with `std::chrono::steady_clock` and
sleeps the remainder of a fixed `1000000 / 60` µs step with
`std::this_thread::sleep_for()` (≈16.667 ms, not a truncated 16 ms). VSync is
not requested because driver behaviour would make the result platform-dependent.
Without this pacing the loop would consume a full CPU core even with no visible
change. The embedded `sh(window)` loop uses the same fixed step; both avoid the
old 16 ms truncation (U20).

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

#### Static cache and supersampling

The retained-mode cache is checked before `clear()`. `Window` sums the
`revision()` of all registered drawables and compares it with the last rendered
value; it also checks `sceneDirty_`, pending uploads, the background colour and
a pending full upload. A cache hit preserves the buffer and upload state and
only presents the existing texture. `Window::invalidate()` is the explicit hint
for changes made outside the tracked APIs; `Drawable::invalidate()` marks one
object. Built-in invalidation covers animations, SDL events, object
registration, input-driven button state, resize, background changes,
`setPixel()` and render-scale changes.

Render scale trades fill rate for quality: a scale of `2` makes the internal
buffer and every geometry guard four times the sampled area before SDL or
`resolveToOutput()` downsamples it. Scale `1` keeps the direct framebuffer path
and avoids both the larger buffer and the CPU average. `Screen::present()` has
the analogous cache: at scale `1` it does nothing, at other scales it only
rewrites the visible framebuffer while its internal buffer is dirty. The
`render_scale_test` regression covers 2× geometry, downsampling, cache skips,
animation invalidation, resize and the screen API.

#### Primitives

`OBJ::rectangle()` and `OBJ::line()` are integer rasterisers.
`OBJ::circle()` builds a 360-point polygon each draw. With `smooth = false`
the polygon is filled with `Help::fillPolygon()` and stroked by 360 line calls.
With `smooth = true`, 4×4 subsamples produce 0..16 coverage per pixel in one
pass. Filled smooth circles are the most expensive ordinary primitive
(929.9 µs at 100×100 here), so prefer `smooth = false` for large circles. The
360-point layout now uses native `std::sin`/`std::cos`; only the public radii
remain `Dezimal`.

The smooth outline path buckets edges by scanline and restricts each edge to
the x-range it can reach, with a per-sample stamp preserving the original
"one hit per sample" rule. That is why the outline is cheaper (607.7 µs) than
the filled smooth circle in this benchmark. Circle deformation is `O(360²)`
only when at least one radius actually differs from its base radius; otherwise
it resets 360 radii in `O(360)`. Animating many `corner` points every frame
still triggers the quadratic neighbour loop.

`OBJ::rounded()` generates `bodyCorner.size() * 13` polygon vertices before
scanline filling; a four-corner button therefore creates 52 vertices. The
Bezier tessellation runs in `double` now, which removed the dominant
`Dezimal::operator/` cost from the frame benchmark.
`OBJ::polygon()` passes `Shape::polygon` straight to the same
`Internal::rasterizePolygon()` core, so an n-gon costs n edges in both the
sharp and the 4×4 smooth path.

#### Transform and opacity cost

An active `Transform` routes the draw through `TransformedTarget<Target>`.
Primitives render into a pooled RGBA buffer the size of the target
(1,920,000 bytes at 800×600); `clearTouched()` resets only the pixels painted
by the previous use, so pooling does not re-clear or re-allocate the full
buffer every frame. `flush()` walks only the destination bounds of the touched
source rectangle, maps each destination pixel back through the inverse affine
transform, and bilinearly samples four source texels. The affine coefficients
come from one native-double calculation per `flush()`; `active()` and the
opacity byte are cached once when the adapter is constructed, so the per-pixel
path performs no decimal comparisons or conversions. Row bounds are computed
in float once per row; the inner loop is Q16 fixed-point integer work.
Pure-opacity draws skip resampling entirely. Compositing is integer
source-over, with cached 256-entry blend tables for opaque destinations.

Cost is therefore proportional to the **transformed footprint**, not to the
whole frame, but a large rotated/scaled shape still costs about 1.8 ms here.
Nesting adapters adds another full-size buffer and another resample pass. The
full-size source buffer is a deliberate trade-off: a smaller bounds-aware
buffer would require bounds hints at every draw call and risks clipping text
overflow or rotated edges. Keeping it full-size costs memory, not measured
runtime.

#### Text cost

One `FT_Library` is shared process-wide. `FT_Set_Pixel_Sizes()` runs only when
the effective size changes, including direct assignment to `Text::size`.
Rasterised 8-bit glyph masks and kerning pairs are cached per `Text` instance
and invalidated when the font path or size changes. A cold 20-codepoint draw
costs 390.0 µs (size 18) or 411.8 µs (size 48) because FreeType loads and
renders every glyph; the cached draw costs 57.4 µs and 99.9 µs, i.e. 6.79×
and 4.12× faster. Animating a text position or colour now reuses those masks.

#### Animation

`Run` owns `AnimationExecution<T>` objects and calls `update()` once per frame.
Each execution reads `std::chrono::steady_clock`, interpolates only enabled
properties, writes the target fields, and removes itself in the frame its
`finished()` becomes true. `LifetimeToken` lets an expired target invalidate
the animation instead of keeping it alive. This path is not separately
benchmarked; it is small compared with transform and smooth-circle work.

#### Framebuffer backend cost

`Screen_` converts RGBA to the framebuffer channel layout byte-by-byte from
the reported bit offsets (host-endian independent); `getPixel()` decodes the
same way. There is no last-packed-colour cache (removed with I08). Every
pixel is still written through `/dev/fb0` mmap; at scale `1` there is no dirty
tracking there. At other scales `present()` caches the internal buffer and
only writes output pixels while it is dirty. It remains slower than the SDL
buffer path and is Linux-specific.

### Unoptimised build

With `-O0 -DNDEBUG -std=c++20` on the same machine, the primitive benchmark
gives these medians. The `-O3` column is from an earlier recording; absolute
numbers shift slightly between runs (see the current Release table above), so
compare only the slowdown within each row:

| Operation | `-O3` | `-O0` | Slowdown |
|---|---:|---:|---:|
| `buffer clear 800x600` | 46.9 µs | 960.2 µs | 20.5× |
| `circle 100x100 smooth=true filled` | 803.3 µs | 3904.6 µs | 4.86× |
| `circle 100x100 smooth=true outline` | 377.1 µs | 2030.1 µs | 5.38× |
| `transform rotate45 scale1.5` | 1863.6 µs | 8789.5 µs | 4.72× |
| `transform opacity0.5` | 2212.8 µs | 9597.6 µs | 4.34× |

Use `-DCMAKE_BUILD_TYPE=None -DCMAKE_CXX_FLAGS=-O0` to reproduce the second
column: `-DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-O0` still appends `-O3`
after `-O0` and therefore does not measure an unoptimised build.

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
./build/pixel_render_scale_test
./build/pixel_polygon_test
./build/pixel_dezimal_test
./build/pixel_bind_test
./build/pixel_structured_api_test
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

The issues that were documented here previously are fixed; see
[`ISSUES.md`](ISSUES.md) for the full list and status. The remaining design
limits are:

- **Shell commands are not sandboxed.** Builtins are handled in-process, but
  every other command runs through `/bin/sh -c` with real filesystem and
  process access. Multi-stage pipelines that contain only shell-compatible
  stages are handed to a single `/bin/sh -c` so they stream correctly;
  pipelines containing Pixel-only builtins still run sequentially. PowerShell
  aliases are translations, not full object pipelines; scriptblocks and .NET
  types are unsupported; see [Shell](#shell).
- **`Frame` content is non-owning.** `content.text`, `content.button` and
  `content.shape` must outlive the frame; the lifetime token protects
  animations, not these raw pointers. Text is drawn before the shape, so a
  filled shape covers the label.
- **`Button`'s `color` animation changes only `style.color`.** The label keeps
  its own `text.style.color`, and a `Frame` colour animation does not reach a
  `Button`'s internal label.
- **Windows are resizable.** `outputWidth()` / `outputHeight()` follow the
  renderer output; `width` / `height` are the internal render resolution after
  applying `renderScale`. Use `setSize()` or resize the SDL window. A resize
  clears the pixel buffer, invalidates the cache and notifies drawables via
  `onWindowResized()`, so objects that cache layout must handle that callback.
  `create()` still requires an accelerated renderer; set
  `SDL_RENDER_DRIVER=software` on headless systems.
- **Moving an animated object stops its animation.** A move gives the object a
  fresh lifetime token, which is safe but ends any animation already attached.
- **Fixed-size circle control array.** `Shape::corner` has exactly 360 entries.
- **Framebuffer backend is Linux-specific** and needs access to `/dev/fb0`;
  it has no dirty-rectangle tracking at scale `1`, unlike the SDL path.
  Supersampling adds a cached internal buffer and `present()`, but still writes
  whole output rows. See [Framebuffer backend](#framebuffer-backend) and
  [Supersampling](#supersampling).
- **Extreme finite transform values remain unsafe in the resampler.**
  `Dezimal` rejects NaN/infinity on conversion and `applyInverse()` rejects
  non-finite *input coordinates*, but very large finite coefficients are not
  filtered and still reach `std::lround()` in `flush()`; keep rotation, scale
  and opacity in a sane range.
- **Nested transforms cost extra memory and passes.** Each active adapter owns
  a full-size pooled source buffer and performs its own resampling walk.

### Remaining errors and warnings (verified 2026-11-30)

Current diagnostics baseline: GCC 13.3.0, `-std=c++20 -O3 -DNDEBUG`, plus a
separate `-Wall -Wextra -Wpedantic` build. `cmake --build build -j 4` completes
with **zero compiler warnings and zero errors** across `Pixel` and all benchmark
and regression targets, including `pixel_structured_api_test`. The seven
regression tests also run clean under AddressSanitizer, UndefinedBehaviorSanitizer
and LeakSanitizer (`-fsanitize=address,undefined -fno-omit-frame-pointer -g`,
`ASAN_OPTIONS=detect_leaks=1`): no leaks, no invalid accesses, no UB reports.
Both checks were repeated in the final pass; the repository still has no
dedicated CMake sanitizer target, so the flags must be passed explicitly. See
[REVIEW.md](REVIEW.md) for the commands and results.

The messages that can still appear are therefore deliberate warnings, error
paths for invalid input or a missing environment, or documented design limits.

#### Deliberate compiler warning

| Warning | Cause | Resolution |
|---|---|---|
| `'Color::RGBADARKRED' is deprecated: use Color::RGBA_DARKRED [-Wdeprecated-declarations]` | The old misspelled constants are kept as `[[deprecated]]` aliases (`include/color.hpp:184`, `:205`) so existing code still compiles. | Use `Color::RGBA_DARKRED` / `Color::RGBA_AZURE`. The warning only appears when a deprecated alias is actually referenced. |

#### Expected runtime error lines

| Message | Source | Meaning / action |
|---|---|---|
| `error: command exited with status N` | `shell/shell_interpreter.hpp` (search the message text; line numbers shift with edits), documented in `shell/help.hpp` | A real `/bin/sh -c` child returned non-zero. The status is kept for `&&` / `||` short-circuiting; check the tool or its arguments. |
| `error: command not found` | real `/bin/sh` / `shell/help.hpp` troubleshooting topic | The executable is not in `PATH`; use `command -v <tool>`. |
| `error: empty command` | `shell/shell_interpreter.hpp` (search the message text) | A pipeline stage had no words before or after `|`; fix the command line. |
| `error: unknown variable <name>` / `error: use set name=value` | `shell/shell_interpreter.hpp` (search the message text) | Invalid variable reference or `set` syntax. |
| `error: no such directory: <path>` / `error: no previous directory` | `shell/shell_interpreter.hpp` (search the message text) | `cd` target is missing or `cd -` has no previous directory. |
| `error: control request failed` / protocol `ERROR ...` | `shell/shell_interpreter.hpp`, `src/IO/control.hpp` | A `pixel` builtin request failed; use `pixel logs` and `pixel status` to see why. An `ERROR` line is a legitimate protocol response, not a field value. |
| `error: no Pixel target matches <query>`, `error: attach to a Pixel process first`, `error: no target attached` | `shell/shell_interpreter.hpp` (search the message text) | `pixel attach` / `pixel get` / `pixel set` without a reachable target. Run `pixel targets` first; under Flatpak use an XDG runtime directory visible to both processes. |
| `error: could not create input pipe`, `error: could not create output pipe`, `error: could not fork command` | `shell/shell_interpreter.hpp` (search the message text) | File-descriptor or process limits exhausted; reduce concurrent children/pipelines. |
| `... ` continuation prompt (`SubmitResult::NeedMore`) | `shell/shell_interpreter.hpp` (`SubmitResult::NeedMore`) | The line has an unterminated quote or an unfinished `if () {}` block; finish the input instead of pressing Enter again. |
| `screen.N init failed: no usable framebuffer` | `src/IO/screen.hpp` control log / `init()` error path | `/dev/fb0` is absent or inaccessible. Use the SDL entry point `sh()` or run the shell from a TTY with framebuffer permissions. |

#### Conditions that still produce wrong output or undefined behavior

| Condition | Result | Mitigation |
|---|---|---|
| Extreme finite values in `rotation`, `scale` or `opacity` | `Dezimal` rejects NaN/infinity and `Transform::applyInverse()` only rejects non-finite *input coordinates* plus near-zero scale; very large finite coefficients still reach `std::lround()` in `TransformedTarget::flush()`. | Keep animation inputs in a sane range; `interpolateToFloat()` and `toOpacity()` already clamp. |
| Scale factor near zero (`< 1e-6`) | Treated as singular; button hit-testing falls back to untransformed bounds and the resampler clamps internally. | Avoid near-zero scale factors. |
| `Frame` content (`text`, `shape`, `button`) destroyed before the frame | Raw pointer dangles; drawing reads freed memory. | Keep content objects alive at least as long as the frame; animations do not own them. |
| Filled shape in a frame with a text label | Text is drawn first, so the shape covers it. | Use a translucent shape colour or attach the label as a separate drawable drawn later. |
| `Button` colour animation | Only `style.color` changes; the label keeps its own `text.style.color`, and a frame colour animation does not reach a button's internal label. | Animate `text.style.color` / the button's own label separately. |
| Scrollback exceeds 200 lines | Oldest lines are dropped. | Increase the deque bound in `Pixel::IO` if a longer history is required. |
| Nested `TransformedTarget` adapters | One full-size pooled buffer and one resample pass per level; cost grows linearly with nesting. | Prefer one transform per draw call. |
| Pipeline containing Pixel-only builtins (`help`, `cls`, `pixel`, ...) | Runs sequentially instead of through a single `/bin/sh -c`, so an infinite producer in such a stage will not finish. | Use real POSIX commands for streaming pipelines (e.g. `yes | head -n 1`). |
| Untrusted shell input | Commands run with full user privileges through `/bin/sh -c`; there is no sandbox or allow list. | Only run trusted input; see `help security`. |
| Headless system without an SDL renderer | `Window::create()` returns `false`; `create()` requests only `SDL_RENDERER_ACCELERATED`. | Set `SDL_RENDER_DRIVER=software` or use the framebuffer backend. |
| Resize uses the old scale or stale layout | The buffer is recalibrated in `update()` when the SDL event arrives; `renderScale` is preserved and drawables that cache geometry must override `onWindowResized()`. | Handle `onWindowResized()`; use `setSize()` with output dimensions and let the automatic invalidation redraw the next frame. |

The measured performance tables above were re-recorded after these fixes. The
correct source-over blending in the smooth primitives and premultiplied
bilinear resampling add roughly 1 ms to the example-like full frame; this is a
deliberate correctness trade-off, not a warning.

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
| `static assertion failed: Pixel::UI::Run supports only ...` | The animated type is not `Frame`, `Button`, `OBJ::Shape` or a Shape-derived type such as `OBJ::Polygon`. |
| `static assertion failed: ... non-const animation target` | A `const` target is rejected at the explicit assertion; animate a non-const object. |
| Animation disappears immediately | `duration` is `0`, `finished()` became true, the object was moved (fresh lifetime token), or the target's lifetime token expired. |
| Animation stops after a move | Expected: a move gives the object a fresh token so the old animation expires. Attach animations after moving. |
| Nothing moves | The property's `enabled` flag is `false`, or `window.update()` is not called in the loop. |
| Rotation/scale/opacity have no effect | The shape was drawn with `rectangle()` / `circle()` / `rounded()` directly; use `OBJ::draw()` or a `Frame`/`Button`. Also check that `rotation.z` (not `x`/`y`) is set. |
| Rotated button responds in the wrong place | Check the scale factors: near-zero scale is treated as singular and hit-testing falls back to the untransformed bounds. Mouse coordinates are scaled into the buffer, so resizing does not desynchronise hit-testing. |
| A static change does not appear | The retained-mode cache skipped the redraw, or direct writes to `pixels` were not uploaded: call `drawable.invalidate()` and set `window.upload.needsFullUpload = true`, or write through `setPixel()`. |
| `setRenderScale()` returns `false` or the buffer has an unexpected size | The value must be finite and within `0.25..4`; `width` / `height` are internal, not output dimensions. Check `renderScale()`, `outputWidth()` / `outputHeight()` and use `getOutputPixel()` for output coordinates. |
| Text is invisible or a button body looks black | `RGB_*` values are now opaque everywhere; a truly transparent color needs `RGBA_*` with alpha below `255`. Also check `Text::color` and the target's `bgColor`. |
| Rounded frame shape does not appear | Set a non-zero `Frame::style.cornerRadius` (it now fills `bodyCorner` automatically). A standalone `Shape` still needs absolute corner coordinates. |
| A polygon draws as a rectangle or nothing | Supply at least three vertices in `Shape::polygon` and use `ShapeType::polygon` (or leave the `Frame` at `_auto`, which detects vertices). `Shape::width` and `height` must be non-zero. |
| `SDL_CreateRenderer()` fails on a headless machine | `create()` requests only an accelerated renderer; try `SDL_RENDER_DRIVER=software`. |
| A second window stops rendering after the first closes | SDL video is reference-counted, and a `Window` destructor clears `Button::activeWindow` only when it still points to that window (U12). With several windows, call `create(window)` explicitly instead of relying on the static default. |
| Fonts do not render | Bundled file was not found; check `fonts/`, `PIXEL_FONT_DIR` or `PIXEL_FONTS_DIR`. A direct path/family still works: `text.setFont("/path/to/font.ttf")`. |
| Framebuffer init fails | No `/dev/fb0` permissions; check user group or run from a TTY. The control log now records the failure. |
| Framebuffer `clear()` fills the wrong area | Not expected any more: `clear()` honors `xoffset`/`yoffset` and bounds-checks the visible area. Check `@ref` coordinates on a non-standard framebuffer. |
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
├── README.md              user-facing documentation
├── ISSUES.md              issue-status inventory
├── REVIEW.md              audit snapshot with evidence and open items
├── COORDINATION.md        shared write coordination between parallel agents
├── cmake-configure.sh     generator-safe configure task helper
├── include/
│   ├── pixel.hpp        public umbrella header
│   ├── color.hpp        RGB/RGBA constants
│   ├── Dezimal.hpp      decimal scalar used by public APIs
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
│   ├── render_scale.hpp scale validation, internal size and downsampling
│   ├── geometry_scale.hpp draw-time geometry guards shared by UI/OBJ/Bind
│   ├── transform.hpp    Rotation / Scale / Transform
│   ├── transformed.hpp  TransformedTarget render adapter
│   ├── bind.hpp         Bind attachment registry, placement and sync
│   ├── structured_api.hpp additive grouped entry points
│   ├── IO/
│   │   ├── screen.hpp   framebuffer backend
│   │   ├── control.hpp  Pixel-Control-Plane registry, server and client
│   │   ├── render.hpp   Pixel::IO object queue
│   │   └── text.hpp     Pixel::IO text I/O and scroll helpers
│   ├── obj/
│   │   ├── obj.hpp      Shape, rectangle, line, circle, polygon rasteriser
│   │   ├── obj2.hpp     rounded/polygon shapes, Polygon, regularPolygon()
│   │   └── text.hpp     FreeType text
│   └── UI/
│       ├── window.hpp   Window, Drawable, Animatable
│       ├── button.hpp   Button
│       ├── frame.hpp    Frame
│       ├── animation.hpp Animation data
│       └── run.hpp      interpolation and execution
├── example/
│   ├── main.cpp         streams shell first, then the full
│                        Frame/Button/Shape animation demo
│   ├── main_window.cpp  setup 1: SDL window frontend (PixelWindow)
│   └── main_screen.cpp  setup 2: framebuffer/TTY frontend (PixelScreen)
│                        (the shell is header-only in shell/)
├── benchmark/
│   ├── bench.hpp        shared timing harness and 800x600 buffer
│   ├── primitives_bench.cpp   rectangle/circle/transform measurements
│   ├── text_bench.cpp         cold and cached glyph-cache measurements
│   ├── window_bench.cpp       dirty-rect clear/upload measurements
│   ├── frame_bench.cpp        deterministic example-like CPU frame
│   ├── shell_bench.cpp        shell tokenize/parse/execute/draw measurements
│   ├── shell_test.cpp         real commands, help, lifecycle and API regression
│   ├── window_regression.cpp  exact old/new upload rectangles + trail test
│   ├── render_scale_test.cpp  2x geometry, downsampling, cache, resize, Screen
│   ├── polygon_test.cpp       polygon/regular-shape regression
│   ├── dezimal_test.cpp       decimal arithmetic checks
│   ├── bind_test.cpp          attachment sync and depth-order regression
│   └── structured_api_test.cpp grouped API entry-point regression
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
