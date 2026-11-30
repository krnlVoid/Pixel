# Pixel issue inventory

Audit date: 2026-11-29; final consolidation 2026-11-30. Sources: all issues documented in `README.md` plus full code audits of every header and benchmark. `README` = already documented there; `NEW` = found during an audit; `STALE` = README claimed a bug that was already fixed. The original 70 entries and all later findings are **FIXED**; the tables keep their recorded history.

Update 2026-11-30: a second read-only audit re-checked all 70 `FIXED` entries against current code (no regression found). The final pass then fixed N01 and N05, added I20/I21 for TTY/SS3 input and D11-D16 for remaining documentation drift, re-ran the full build and all seven tests, and repeated the warning and sanitizer checks. A later consumer-readiness pass closed N02, N03, N04 and the polygon conversion regression N07. Evidence and limits are recorded in `REVIEW.md`; all later entries are listed below.

## Core rendering / text (`include/`, `src/obj/`, `src/transformed.hpp`)

| ID | Status | Origin | Issue |
|---|---|---|---|
| C01 | FIXED | README | Alpha byte `0` is treated differently by `Text`, `Window`, `TransformedTarget` and `Screen_`. Unify on: alpha `0` = opaque (legacy `RGB_*` convention). |
| C02 | FIXED | README | Smooth `circle()` / `rounded()` blenders force `0xFF` alpha and drop destination alpha. |
| C03 | FIXED | README | Smooth `rounded()` outline double-counts subsamples at corners (coverage > 16). |
| C04 | FIXED | STALE | README says `obj2.hpp` has no include guard; it already has `#pragma once`. |
| C05 | FIXED | STALE | README says `circle()` has a redundant first supersampling pass; branches are exclusive. |
| C06 | FIXED | README | `FcInit()` without `FcFini()` (LeakSanitizer). |
| C07 | FIXED | NEW | `Color::RGBADARKRED` / `Color::RGBA_ZURE` are misspelled; documented names do not exist. |
| C08 | FIXED | NEW | `help.hpp` uses `std::getenv` without `<cstdlib>`. |
| C09 | FIXED | NEW | `TransformedTarget::getPixel()` composites translucent primitives against synthetic `bgColor`, then again over the real target. |
| C10 | FIXED | NEW | Bilinear resampling lerps straight-alpha texels → dark halos at transparent edges. |
| C11 | FIXED | NEW | Smooth coverage bounds use `int` casts/arithmetic that can overflow near `INT_MIN/MAX`. |
| C12 | FIXED | NEW | Circle deformation radii are stale after `width`/`height` change. |
| C13 | FIXED | NEW | Shared `FT_Library`, `Text::face_->glyph` and default preset are not thread-safe. |

## UI / animation (`src/UI/`, `src/lifetime.hpp`, `example/`)

| ID | Status | Origin | Issue |
|---|---|---|---|
| U01 | FIXED | README | `Window` is copyable though it owns raw SDL handles → double destroy. |
| U02 | FIXED | README | `Window::close()` calls process-global `SDL_Quit()`; second window breaks. |
| U03 | FIXED | README | `create()` is not idempotent and leaks partially created SDL resources. |
| U04 | FIXED | README (partial) | `render()` passes a null texture to `SDL_RenderCopy()` when texture creation failed. |
| U05 | FIXED | NEW | `render()` before `create()` discards the constructor's full-frame dirty rect → garbage first frame. |
| U06 | FIXED | README | Resize kept the old pixel buffer/texture size and stretched the copy (blurry), forced the window back to its old size (jank) and mapped mouse coordinates incorrectly. The framebuffer, texture capacity and dirty rectangles are now recalibrated on resize, drawables are notified and mouse coordinates are scaled into the buffer. |
| U07 | FIXED | README | Registered `Frame`/`Button` destructors do not unregister → dangling pointers. |
| U08 | FIXED | NEW | Control-plane numeric parsing silently truncates oversized integers. |
| U09 | FIXED | NEW | Non-positive `Window` dimensions wrap `size_t` in the pixel buffer allocation. |
| U10 | FIXED | NEW | Control field `frames` counts render attempts, not presented frames. |
| U11 | FIXED | README | `Button::clone()` copies transient `hover`/`pressed`/`click` state. |
| U12 | FIXED | README | `Button::activeWindow` is global and can dangle. |
| U13 | FIXED | README | Button hit-testing ignores rotation/scale. |
| U14 | FIXED | README | `Frame::drawContent()` never draws `content.button`. |
| U15 | FIXED | README | `Frame::style.cornerRadius` has no rendering effect. |
| U16 | FIXED | README | Moving an animated object transfers `LifetimeToken` but leaves the animation pointing at the old address. |
| U17 | FIXED | README | `const` animation targets pass `IsAnimationTargetV` and fail deep inside `apply()`. |
| U18 | FIXED | README | Looping animations discard overshoot. |
| U19 | FIXED | NEW | Rounded button uses unclipped absolute `bodyCorner` bounds while rectangular branch clips. |
| U20 | FIXED | NEW | Example pacing used `1000 / 60 == 16` ms (≈62.5 fps) and the embedded shell loop used `SDL_Delay(16)` (≈62.5 fps). Both now use an exact `steady_clock` / `sleep_for` 60 fps step. |
| U21 | FIXED | NEW | Public `Window::objects` may contain `nullptr`; `update()`/`render()` crash. |
| U22 | FIXED | USER | Attachment only repositioned children temporarily during drawing, so host movement never reached stored child geometry/hit-testing; the polygon label was a separate frame and did not follow. `Bind::sync()` now propagates host bounds persistently in depth order; nested children, detach and cycles are handled. |
| U23 | FIXED | USER | Shell buttons shifted/disappeared after resize because `style.smooth` (antialiasing) also enabled resize scaling. AA and `smoothResize` are separate opt-ins; the shell layout stays untouched. |
| U24 | FIXED | USER | An attached label drifted out of its polygon when the window grew: `Bind::sync()` ran again while `ShapeGeometryGuard` had scaled the host, so the child position was scaled twice. Scaled draw entry points sync authored bounds first; `drawChildren()` no longer syncs inside an active scale guard. |

## IO / framebuffer / control plane (`src/IO/`)

| ID | Status | Origin | Issue |
|---|---|---|---|
| I01 | FIXED | README | `Pixel::IO::objects` is not `inline` → multiple definition across TUs. |
| I02 | FIXED | README | `addPixel()` writes `{x,y,color}` into `Object{x,y,width,height,color}` → `render()` draws nothing. |
| I03 | FIXED | NEW | `render()` can wrap `x + width` / `y + height` and paint at the wrong pixel. |
| I04 | FIXED | README | Framebuffer `clear()` ignores `xoffset`/`yoffset`. |
| I05 | FIXED | README | `Screen_::getPixel()` hardcodes alpha `0xFF`, ignoring `transp`. |
| I06 | FIXED | README | Packed color read/write assumes little-endian CPU. |
| I07 | FIXED | NEW | Failed `Screen_::init()` is logged as successful. |
| I08 | FIXED | NEW | `packColor()` cache is an unsynchronized shared member → data race. |
| I09 | FIXED | NEW | `InputDecoder` accepts invalid UTF-8 lead/continuation bytes. |
| I10 | FIXED | NEW | CSI modifier parameters (`ESC [ 1 ; 5 A`) are misparsed as `Home`. |
| I11 | FIXED | NEW | `readEscape()` swallows the byte after a non-CSI `ESC`. |
| I12 | FIXED | NEW | `readByte()` treats `EINTR` as EOF. |
| I13 | FIXED | NEW | `IgnoreSigPipe` installation/restoration is not thread-safe. |
| I14 | FIXED | NEW | Control callbacks run after copying under mutex and can use destroyed objects. |
| I15 | FIXED | NEW | `serverFd_` is written by `stop()` while the poll thread reads it. |
| I16 | FIXED | NEW | `request()` reports success for a response without the mandatory `END`. |
| I17 | FIXED | NEW | Shutdown can block up to seconds on a stalled client. |
| I18 | FIXED | NEW | A failed server start is permanently latched by `call_once`. |
| I19 | FIXED | NEW | Object/field/action names are not percent-encoded on the wire. |
| I20 | FIXED | NEW | Raw TTY mode left `IXON` enabled, so Ctrl-S (`0x13`) was consumed as software flow control instead of reaching the shell as `CtrlS`. `RawTerminal` now clears `IXON` and restores the original termios state. |
| I21 | FIXED | NEW | SS3 page sequences `ESC O 5 ~` / `ESC O 6 ~` were decoded as `Unknown`. `InputDecoder` now accepts parameter bytes in SS3 and maps them to `PageUp` / `PageDown`. |


## Shell / build (`shell/`, `benchmark/`, CMake)

| ID | Status | Origin | Issue |
|---|---|---|---|
| S01 | FIXED | NEW | Whole-word `$` expansion fast path drops suffixes (`$HOME/bin` → empty). |
| S02 | FIXED | NEW | Single quotes do not suppress `$` expansion. |
| S03 | FIXED | NEW | Backslash-escaped `#` survives into builtin `echo` (`file\#1`). |
| S04 | FIXED | NEW | Alias translation treats `>`/`;` inside quoted arguments as operators. |
| S05 | FIXED | NEW | Unterminated quotes are silently accepted instead of `NeedMore`/error. |
| S06 | FIXED | NEW | Empty pipeline stages are accepted (`echo hi |`). |
| S07 | FIXED | NEW | Pipelines buffer upstream output sequentially → `yes | head -n 1` never finishes. |
| S08 | FIXED | NEW | Theme changes do not recolor normal output lines. |
| S09 | FIXED | NEW | `SDL_MOUSEWHEEL_FLIPPED` is ignored. |
| S10 | FIXED | NEW | `Session` is copyable but shares one control-registration id. |
| B01 | FIXED | README | `project(Pixel)` enables C although the project is C++ only. |
| B02 | FIXED | README | `FONTCONFIG_LIBRARY_DIRS` are not passed to the linker. |
| B03 | FIXED | README | Build assumes `SDL2::SDL2` / `Freetype::Freetype` imported targets exist. |
| B04 | FIXED | NEW | `shell_test.cpp` has stale labels for `&&` and UTF-8 backspace. |

## New findings from the 2026-11-30 audit

`AUDIT` = found by the second read-only audit; `DOC` = documentation drift found
in `README.md` and corrected there. Details and file:line evidence are in
`REVIEW.md`.

| ID | Status | Origin | Issue |
|---|---|---|---|
| N01 | FIXED | AUDIT | `shell/shell.hpp` embedded window loop used `SDL_Delay(16)` (≈62.5 fps) while `example/main.cpp` used exact `chrono` 60 fps pacing. Both loops now use the same `steady_clock` / `sleep_for` step; README and embedded help describe one pacing rule. |
| N02 | FIXED | AUDIT | `include/pixel.hpp` defined `EXIT_SUCCESS` / `EXIT_FAILURE` unconditionally. It now includes `<cstdlib>` and defines only its own `PIXEL_VERSION_*` macros. |
| N03 | FIXED | AUDIT | `Bind::sync()` mutated child geometry without invalidating retained-mode scenes. It now bumps a bind revision only when bounds or opacity actually change; `Window::render()` includes that revision. `pixel_bind_test` covers a static scene whose attached child moves. |
| N04 | FIXED | AUDIT | `build/PixelShell` was a stale artifact; no `PixelShell` CMake target exists. The binary was removed. |
| N05 | FIXED | AUDIT | Help and README disagreed about `;`. Pixel tokenises/parses newlines and `;` as statement separators; redirection, globs and command substitution stay in the `/bin/sh -c` source. Both help and README now say so, and `shell_test.cpp` covers the behaviour. |
| N06 | FIXED | AUDIT | `PixelScreen` could be launched from a desktop terminal/SSH session and write directly to `/dev/fb0`, disturbing the running desktop (green flicker). `example/main_screen.cpp` now recognises real `/dev/ttyN` consoles via stdin, `SUDO_TTY` or sudo's own stdin and refuses to start otherwise. The first `VT_GETSTATE` version falsely rejected `sudo use_pty` on a real VT; the name-based version was tested for both the non-VT rejection and the simulated `SUDO_TTY=/dev/tty4` acceptance path. Real-VT end-to-end run still outstanding. |
| N07 | FIXED | AUDIT | A finite but out-of-range `Dezimal` (for example `1e1000000`) threw from `toDouble()` / `toFloat()` / `toLongLong()`, aborting an otherwise valid polygon draw. The conversion boundary now clamps to the target type's limits; the rasteriser drops unusable vertices and keeps the rest. `pixel_polygon_test` covers the extreme coordinate. |
| D01 | FIXED | DOC | README claimed `CMake: Build` builds all targets; it now builds only `--target Pixel`, and `--fresh` is described as a cache reset rather than a build-directory clean. |
| D02 | FIXED | DOC | README described `example/main.cpp` as only the animation demo; it now states that the header-only shell runs first and the demo follows after it returns. The demo was unreachable (`return 0` before the window code) until the file was changed externally at 11:48. |
| D03 | FIXED | DOC | README said `RGB_*` is invisible for text and that alpha-`0` promotion was inconsistent; corrected to "alpha `0` means opaque everywhere", with source-over limited to compositing paths. |
| D04 | FIXED | DOC | README said `Frame::style.cornerRadius` has no rendering effect; `src/UI/frame.hpp:276-324` implements it. |
| D05 | FIXED | DOC | README declared `LifetimeToken(LifetimeToken&&)` as transferring the token; `src/lifetime.hpp:30-38` creates a fresh token. |
| D06 | FIXED | DOC | README's `IsAnimationTarget` trait and static-assert message omitted Shape-derived types; corrected to match `src/UI/run.hpp`. |
| D07 | FIXED | DOC | README claimed every header compiles standalone; `src/UI/button.hpp` needs `frame.hpp` included first. Verified by `g++ -std=c++20 -fsyntax-only` over all headers. |
| D08 | FIXED | DOC | README performance section: stale medians, wrong window-benchmark descriptions (cache check only), wrong sample/warm-up claims, and two conflicting `-O3` columns. Table re-measured 2026-11-30; see `REVIEW.md`. |
| D09 | FIXED | DOC | README shell section: missing `control` help topic and `pixel` / `control` builtins, unsupported `ESC O 5~` / `ESC O 6~` key rows, wrong control-plane ID numbering and `Session` fields, stale error-message line numbers. |
| D10 | FIXED | DOC | README layout and limitations: added `src/IO/control.hpp`, `src/bind.hpp`, three benchmark tests, `ISSUES.md` / `REVIEW.md` / `COORDINATION.md`; removed stale namespace-scope-variable and `Screen_` colour-cache claims; narrowed NaN/infinity warning to extreme finite values. |
| D11 | FIXED | DOC | Embedded help now matches the code: single-`/bin/sh` native pipelines, Pixel-side `;` / `&&` / `||`, `true` / `false` / `pixel` builtins, process-wide control IDs, `window.1.width` rw, `frames` as presented frames, `Write-Error` as plain echo, 900×490 shell window and the chrono-paced loop. |
| D12 | FIXED | DOC | README build requirements now state CMake ≥3.24 for `cmake-configure.sh`, add pkg-config and POSIX headers, remove the invented GCC-16 transitive-include story, and use the measured 4.72× / 4.86× `-O0` slowdowns. |
| D13 | FIXED | DOC | README API details now reflect `precision() + 4` division digits, internal `double` uses, suffixed animation fields, `interpolateDecimal()` / `interpolateToFloat()` behaviour, `resetCircle()` bounds-derived radii, the pure-opacity fast path and `applyInverse()`'s input-only finite check. |
| D14 | FIXED | DOC | README shell sections now describe native and builtin pipelines, parser-owned `;`, history recorded only after a successful parse, SS3 page keys, Ctrl-S with `IXON` cleared, and the corrected chrono loop used by both `sh(window)` and the custom-frame example. |
| D15 | FIXED | DOC | README performance/limitations now present all tables as representative recorded runs, use the re-measured text numbers (390.0/411.8 µs cold, 57.4/99.9 µs cached) and 3.121 ms animated frame, and correct the stale U12, Shape-derived assert, invalidation/full-upload and `applyInverse()` rows. |
| D16 | FIXED | DOC | README test/layout sections now list `pixel_structured_api_test`, `src/structured_api.hpp` and `benchmark/structured_api_test.cpp`, no longer claim every issue entry is fixed, and report the repeated warning/sanitizer baseline instead of an unverified one. |
| D17 | FIXED | DOC | Added two explicit frontend targets instead of one ambiguous demo target: `PixelWindow` (`example/main_window.cpp`, `Pixel::Shell::sh(window)`) and `PixelScreen` (`example/main_screen.cpp`, `Pixel::Shell::_sh(screen)`). README now documents both setups, the two VS Code build tasks and the TTY/`/dev/fb0` requirements; `Pixel` remains the streams-shell + animation demo. |


## Verification

Final integration (2026-11-30, after the code and documentation fixes):

```bash
cmake -S . -B build -DPIXEL_BUILD_BENCHMARKS=ON
cmake --build build -j 4
for t in pixel_bind_test pixel_dezimal_test pixel_polygon_test pixel_shell_test \
         pixel_window_regression pixel_render_scale_test pixel_structured_api_test; do
  ./build/$t
done
```

All targets build and all seven tests pass. `pixel_structured_api_test` covers
the grouped entry points in `src/structured_api.hpp`; its initial two failures
were resolved before the final run. The transient build error from the old
`Pixel::UI::retainSdlVideo()` call is also resolved.

Warning and sanitizer checks were repeated in the final pass:

```bash
cmake -S . -B /tmp/opencode/pixel-warn-build -DPIXEL_BUILD_BENCHMARKS=ON \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build /tmp/opencode/pixel-warn-build -j 4
# 0 warnings, all targets built

cmake -S . -B /tmp/opencode/pixel-asan-build -DPIXEL_BUILD_BENCHMARKS=ON \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build /tmp/opencode/pixel-asan-build -j 4
ASAN_OPTIONS=detect_leaks=1 \
  /tmp/opencode/pixel-asan-build/pixel_bind_test   # and the other six: OK
```

Both checks used fresh build directories. `python3 /tmp/opencode/mdcheck.py`
reports balanced fences, no duplicate slugs, no broken TOC/anchor links, no
table-column problems and no trailing whitespace in `README.md` / `ISSUES.md`.
The benchmark tables in `README.md` are labelled as representative recorded
runs; the animated example-like frame is ≈3.12 ms. The `-O0` comparison column
remains an earlier recording and is marked as such.
