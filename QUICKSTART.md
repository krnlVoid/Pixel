# Pixel — Quick Start

Pixel is a **header-only C++20 library**. One include is enough:

```cpp
#include <pixel.hpp>
```

It renders into an in-memory pixel buffer and presents it through either an
SDL2 desktop window or a Linux framebuffer (`/dev/fb0`). On top of that it adds
text (FreeType + Fontconfig), UI objects, animations, input decoding, a shell,
and a local control plane for talking between Pixel processes.

The flat, old functions still work. The grouped paths shown here are the
recommended entry points: completion shows a few categories instead of hundreds
of unrelated suggestions. Everything is additive — nothing was removed.

---

## 1. A first window

```cpp
#include <pixel.hpp>

int main() {
    Pixel::UI::Window window(800, 600);
    if (!window.create())                       // calls init() when needed
        return 1;

    window.setName("Pixel");

    Pixel::OBJ::Text text(40, 40, "Hello Pixel");
    text.style.color = 0xFFFFFFFFu;                   // RGBA white

    Pixel::UI::Frame frame(window);
    frame.geometry = {40, 40, 200, 60};
    frame.content.text = &text;

    Pixel::UI::Animation anim;
    anim.position = {true, 40, 40, 400, 300};
    anim.timing.duration = 2000;
    anim.timing.loop = true;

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

The grouped equivalent of the lifecycle call is
`Pixel::UI::Window::Lifecycle::create(window)`. Both call the same code.

---

## 2. Drawing a shape directly

```cpp
Pixel::OBJ::Shape shape;
shape.bounds.x = 40;
shape.bounds.y = 40;
shape.bounds.width = 200;
shape.bounds.height = 80;
shape.style.color = 0xFF3366FFu;

// Antialiasing is NOT resize scaling. Use both names explicitly:
Pixel::OBJ::Shape::Rendering::setAntialiasing(shape, true);
Pixel::OBJ::Shape::Rendering::setResizeSmoothly(shape, false);

Pixel::OBJ::Shape::Draw::rectangle(window, shape);
Pixel::OBJ::Shape::Draw::line(window, 40, 130, 240, 130, 0xFFFFFFFFu);

Pixel::OBJ::Shape::Circle::initialize(shape);
Pixel::OBJ::Shape::Draw::circle(window, shape);

Pixel::OBJ::Shape::Polygon::regular(shape, 6);
Pixel::OBJ::Shape::Draw::polygon(window, shape);
```

Other grouped shape helpers:

```cpp
Pixel::OBJ::Shape::Circle::reset(shape);
Pixel::OBJ::Shape::Circle::update(shape);
Pixel::OBJ::Shape::Circle::deform(shape, 90, 12, 40);
Pixel::OBJ::Shape::Draw::rounded(window, shape);
```

`Polygon` is still a normal `Shape`. The correctly spelled alias
`Pixel::Polygon` is available; vertex helpers live under
`Shape::Polygon::regular()`.

---

## 3. Colors

A color is **not** a struct or a `Dezimal`. It is a packed `std::uint32_t`
(`0xAARRGGBB`). Raw hex values work, but named `Color::*` constants are easier
to read:

```cpp
shape.style.color    = Color::RGBA_CYAN;    // 0xFF00FFFF, opaque cyan
shape.style.color    = Color::RGB_RED;      // 0x00FF0000, rendered opaque
text.style.color     = Color::RGBA_WHITE;
window.framebuffer.bgColor = Color::RGBA_BLACK;
```

| Family / helper | Packed value | Use it when |
|---|---|---|
| `Color::RGB_*` | `0x00RRGGBB` | You want a plain opaque color. Alpha byte `0` is promoted to opaque on every raster path. |
| `Color::RGBA_*` | `0xAARRGGBB` | Alpha matters: SDL's `ARGB8888` texture, translucent drawing, animation color interpolation. |
| `Color::RGB(r, g, b)` | `Color::RGBA(r, g, b, 255)` | You want to build an opaque color from separate channels. |
| `Color::RGBA(r, g, b, a)` | `0xAARRGGBB`; `a` defaults to `255` | You want to build a color with explicit alpha from separate channels. |

Both helpers are `constexpr` and return `std::uint32_t`:

```cpp
std::uint32_t opaque = Color::RGB(255, 0, 0);         // 0xFFFF0000
std::uint32_t half   = Color::RGBA(255, 0, 0, 128);  // 0x80FF0000
```

`Color::RGB(255, 255, 255)` is `0xFFFFFFFF`, while the constant
`Color::RGB_WHITE` is `0xFFFFFF` (alpha `0`). Both look opaque because Pixel
treats alpha `0` as opaque everywhere. Use `1..254` only for real translucency:
direct pixel/rectangle writes replace the color, while antialiased and
compositing paths blend it source-over.

`Color` lives in `<color.hpp>` and is available through `<pixel.hpp>`; include
`<color.hpp>` explicitly if you use colors without the rest of Pixel.

---

## 4. Sizes and scaling

This is the most common source of confusion. The library uses two sizes:

| Meaning | Access |
|---|---|
| Window/framebuffer size (what the user sees) | `Pixel::UI::Window::View::outputWidth(window)` / `outputHeight(window)` / `outputSize(window)` |
| Internal render resolution (what the rasterizer writes) | `window.geometry.width` / `window.geometry.height` |
| Framebuffer output size | `_Screen::Screen_::View::outputSize(screen)` |
| Framebuffer render resolution | `screen.geometry.width` / `screen.geometry.height` |
| Render scale, clamped to `0.25..4`, default `1` | `Window::View::setRenderScale(window, 1.5)` / `Screen_::View::setRenderScale(screen, 1.5)` |

At scale `1` both sizes are identical and writes go directly to the
framebuffer. Above `1`, Pixel draws into a larger CPU buffer and downsamples on
present. Static scenes are rasterized once and cached; mutating a drawable or
the pixel buffer directly requires `invalidate()`. Animations, input, resize,
`clear()` and background changes invalidate automatically.

---

## 5. Text and fonts

```cpp
Pixel::OBJ::Text text(20, 20, "Hello");
text.style.size = 24;
text.style.color = 0xFF00FF00u;

Pixel::OBJ::Text::Rendering::setResizeSmoothly(text, true);

const char* file = Pixel::OBJ::Text::Font::file(
    Pixel::OBJ::FontPreset::Inter
);
const char* family = Pixel::OBJ::Text::Font::family(
    Pixel::OBJ::FontPreset::Inter
);
std::string bundled = Pixel::OBJ::Text::Font::bundledPath(
    Pixel::OBJ::FontPreset::Inter
);
```

`Pixel::IO::Text::String` and `Pixel::IO::Text::Lines` group the string helpers:

```cpp
std::string key = Pixel::IO::Text::String::lower(
    Pixel::IO::Text::String::trim("  FILES  ")
);

auto lines = Pixel::IO::Text::Lines::split("a\nb");
std::string joined = Pixel::IO::Text::Lines::join(lines); // trailing '\n'
```

---

## 6. UI objects, animation and binding

```cpp
Pixel::UI::Frame frame(window);
Pixel::UI::Frame::View::setVisible(frame, true);
Pixel::UI::Frame::View::setEnabled(frame, true);
auto transform = Pixel::UI::Frame::View::transform(frame);

Pixel::UI::Button button;
Pixel::UI::Button::Rendering::setAntialiasing(button, true);
Pixel::UI::Button::Rendering::setResizeSmoothly(button, true);
Pixel::UI::Button::View::setEnabled(button, false);

auto blink = Pixel::UI::Animation::Factory::blink(
    400, 0xFF000000u, 0xFFFFFFFFu
);
auto move = Pixel::UI::Animation::Factory::move(0, 0, 100, 100, 1000);
auto fade = Pixel::UI::Animation::Factory::fade(0, 1, 500);

Pixel::OBJ::Shape parent;
Pixel::OBJ::Shape child;
Pixel::Bind::Graph::Attach::link(parent, child);
Pixel::Bind::Graph::Draw::children(window, parent);
```

`Pixel::Bind::NoScale` is the default for helpers that do not carry a render
scale. It shares the same geometry guard used by `Window::ResizeScale`.

---

## 7. Framebuffer screen

```cpp
Pixel::Screen screen;                  // alias of _Screen::Screen_
if (!_Screen::Screen_::Lifecycle::init(screen))
    return 1;

_Screen::Screen_::View::setRenderScale(screen, 1.5);
_Screen::Screen_::Pixels::set(screen, 10, 10, 0xFFFFFFFFu);

std::uint32_t color = 0;
_Screen::Screen_::Pixels::get(screen, 10, 10, color);
_Screen::Screen_::Pixels::outputPixel(screen, 10, 10, color);
_Screen::Screen_::View::present(screen);
```

There is no lowercase `Pixel::shell` namespace. Keep the capital `S` in
`Pixel::Shell`.

---

## 8. Shell in ten lines

```cpp
Pixel::Shell::Session session;

// Full result, including the clear flag of `cls` / `clear`:
auto outcome = Pixel::Shell::Execution::run(session, "pwd", false);
Pixel::Shell::Runtime::Streams::flush(
    session, std::cout, outcome.clearOutput
);

// Pure command-line session: no SDL window, no framebuffer:
Pixel::Shell::Entry::Streams::run(std::cin, std::cout);
```

Entry points:

| Canonical call | Target |
|---|---|
| `Pixel::Shell::Entry::Desktop::run(window)` | SDL window, owns the 60 fps loop |
| `Pixel::Shell::Entry::Framebuffer::run()` | singleton `Screen_` / `/dev/fb0` |
| `Pixel::Shell::Entry::Framebuffer::run(screen)` | explicit `Screen_` |
| `Pixel::Shell::Entry::Streams::run(in, out)` | streams only |
| `Pixel::Shell::sh()` | desktop when a display exists, otherwise framebuffer |

Shell modes are `ShellMode::FRAMEBUFFER` and `ShellMode::STREAMS`. The old
`WITH_WINDOW` / `WITHOUT_WINDOW` values still exist as aliases, but the wording
is misleading: `WITH_WINDOW` means the framebuffer, not SDL. The
`_sh(in, out, mode)` overload now always uses the given streams, so a mode can
no longer silently discard them.

More grouped shell entry points:

```cpp
Pixel::Shell::Manual::page("files");
Pixel::Shell::Manual::Index::topics();
Pixel::Shell::Syntax::Lexer::run("echo hi");
Pixel::Shell::Syntax::Parse::run("echo hi");
Pixel::Shell::Commands::Display::cls(session);
Pixel::Shell::Session::Submit::run(session, "echo hi", false);

auto view = Pixel::Shell::View::Create::make(session);
Pixel::Shell::ShellView::Presentation::tick(*view);
Pixel::Shell::ShellView::Interaction::insert(*view, "exit");
Pixel::Shell::Cursor::Blink::animation();
```

The old `submit()` returns only `SubmitResult` and drops `clearOutput`. Use
`submitDetailed()`, `Execution::run()` or `Session::Submit::run()` when the
clear flag matters.

---

## 9. Input decoding

```cpp
auto event = Pixel::IO::Input::Decode::read();
if (event.content.text == "a") { /* ... */ }

auto key = Pixel::IO::Input::Decode::key(Pixel::IO::KeyCode::Up);
auto typed = Pixel::IO::Input::Decode::text("hello");

std::string input = "abc";
Pixel::IO::Input::Edit::backspace(input);       // "ab"
Pixel::IO::Input::Edit::insert(input, "x");     // "abx"

int byte = Pixel::IO::Input::Byte::read();
bool ready = Pixel::IO::Input::Byte::ready(25);
```

`ShellView::onInput()` is the single bridge between decoded events, SDL keys
and the shell session.

---

## 10. Control plane with typed C++ wrappers

```cpp
Pixel::Control::ensureServer();

auto targets = Pixel::Control::Bus::Discovery::targets();
if (!targets.empty()) {
    const std::string& path = targets.front().path;

    auto width = Pixel::Control::Bus::Typed<int>::get(
        path, "window.1.width"
    );
    if (width.ok)
        std::cout << width.value << '\n';

    auto written = Pixel::Control::Bus::Typed<int>::set(
        path, "window.1.width", 640
    );

    auto called = Pixel::Control::Bus::Typed<std::string>::call(
        path, "session.1.submit", {"echo hi"}
    );
    if (called.ok)
        std::cout << called.value << '\n';
}
```

The local process needs no socket:

```cpp
auto& registry = Pixel::Control::Bus::Registry::get();
std::string id = registry.add("counter");
registry.expose(
    id, "value",
    [] { return std::string("0"); },
    [](const std::string&) { return true; }
);

auto objects = Pixel::Control::Bus::Local::objects();
auto fields = Pixel::Control::Bus::Local::fields(id);
```

`Typed<T>::get/set` parse `VALUE` replies into `data.ok`, `data.value` and
`data.lines`.
`Typed<T>::call` does the same for `OK` replies. The string protocol remains
available through `Bus::Request::send(path, line)` and the `pixel ...` shell
commands.

---

## 11. Grouped data fields

Data members are grouped by purpose; the old flat names are gone (breaking
change). The most common moves:

| Old | Now |
|---|---|
| `window.width` / `height` / `pixels` | `window.geometry.width` / `height`, `window.framebuffer.pixels` |
| `window.objects` / `running` / `mouseX` | `window.scene.objects`, `window.state.running`, `window.input.mouseX` |
| `screen.width` / `pixels` / `dirty` | `screen.geometry.width`, `screen.framebuffer.pixels` / `dirty` |
| `shape.x` / `color` / `rotation` | `shape.bounds.x`, `shape.style.color`, `shape.motion.rotation` |
| `text.size` / `color` | `text.style.size` / `text.style.color` |
| `frame.bounds` / `cornerRadius` | `frame.geometry`, `frame.style.cornerRadius` |
| `button.bounds` / `smoothResize` | `button.geometry`, `button.style.smoothResize` |
| `anim.duration` / `loop` | `anim.timing.duration` / `loop` |
| `event.key` / `event.text` | `event.identity.code` / `event.content.text` |
| `session.input` / `done` / `workingDirectory` | `session.io.input`, `session.state.done`, `session.directory.working` |

The canonical type name is `OBJ::Polygon` (`Pixel::Polygon` is the top-level
alias). `OBJ::Polygon::bounds()` became `extents()`; `Shape::bounds` is now a
data group.

---

## 12. Compatibility map

| Canonical | Compatibility path |
|---|---|
| `OBJ::Shape::Draw::rectangle` | `OBJ::rectangle` |
| `UI::Window::View::setRenderScale` | `window.setRenderScale()` |
| `Screen_::View::outputSize` | `screen.geometry.outputWidth()` / `outputHeight()` |
| `Shell::Entry::Streams::run(in, out)` | `Shell::_sh(in, out)` |
| `Shell::Manual::page(name)` | `Shell::Help::topic(name)` |
| `Shell::Execution::run(...)` | `session.submit(...)` |
| `Shell::ShellView::Presentation::drawTo` | `view.drawTo()` |
| `Control::Bus::Typed<T>::get/set/call` | `pixel get/set/call` strings |
| `ShellMode::FRAMEBUFFER` / `STREAMS` | `WITH_WINDOW` / `WITHOUT_WINDOW` |
| `OBJ::Polygon` | `Pixel::Polygon` | canonical spelling with a top-level alias |

Top-level aliases `Pixel::Screen`, `Pixel::Shape`, `Pixel::Animation` and
`Pixel::ShellView` are kept for old code. `Dezimal` stays the public scalar
type; hot loops still use integers and `double`.

---

## 13. Build and test

```bash
cmake -S . -B build -DPIXEL_BUILD_BENCHMARKS=ON
cmake --build build -j4

./build/pixel_render_scale_test
./build/pixel_window_regression
./build/pixel_bind_test
./build/pixel_polygon_test
./build/pixel_dezimal_test
./build/pixel_shell_test
./build/pixel_structured_api_test
```

`compile_commands.json` is generated automatically in the build directory.
VSCode should have **one** C++ completion provider active: Microsoft C/C++
**or** clangd, never both. The workspace recommends Microsoft C/C++ and
disables word-based suggestions so completion shows the grouped API instead of
random words.

---

## 14. Where to go next

- [README.md](README.md) — full reference, architecture, performance notes.
- `help start`, `help ui`, `help control` inside the shell.
- `example/main.cpp` — complete animation example.
- `benchmark/structured_api_test.cpp` — executable example of every group.
- `shell/help.hpp` — all built-in help pages.
