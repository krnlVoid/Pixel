# REVIEW — Pixel audit snapshot (2026-11-30)

This file records the documentation/source audit of the Pixel project and the
final verification pass. It is the evidence appendix for `README.md` and
`ISSUES.md`; it is not a user guide or the issue tracker:

- `README.md` — user-facing documentation, corrected to match the code.
- `ISSUES.md` — issue-status inventory with every finding and its current status.
- `REVIEW.md` (this file) — what was checked, what was found, how it was
  verified, and what remains deliberately unverified.

## 1. Scope and method

Audited paths: `CMakeLists.txt`, `cmake-configure.sh`, `.vscode/`,
`example/main.cpp`, `example/main_window.cpp`, `example/main_screen.cpp`,
`include/`, `src/`, `shell/`, `benchmark/`, `README.md`, `ISSUES.md` and the
embedded help in `shell/help.hpp`. Seven independent
read-only reports covered README (core/UI/animation, shell/performance, build,
limits) plus `ISSUES.md` and the source tree. Findings were re-checked against
the current files before each documentation edit.

The audit itself was read-only. The final consolidation also made small code
fixes where the documentation would otherwise have stayed wrong: exact
`chrono` pacing in `shell/shell.hpp`, `IXON` clearing in `RawTerminal`, SS3
page-key decoding in `InputDecoder`, corresponding shell tests, and the
`applyInverse()` comment. A transient build failure in `src/structured_api.hpp`
(unqualified `retainSdlVideo()`) was corrected externally at 12:13:57 before
the final build.

**Parallel-work caveat.** Another tab edited the same project at the same time.
Its mtimes were checked before each write and its usable changes were
incorporated rather than overwritten. All final checks below were run after the
last observed external edit.

## 2. Executive verdict

- All **70** original entries marked `FIXED` in `ISSUES.md` (C01–C13, U01–U24,
  I01–I19, S01–S10, B01–B04) are backed by the current code. No regression was
  found in those fix paths.
- The final pass fixed N01 (shell pacing), N05 (`;` semantics) and N06
  (`PixelScreen` desktop-terminal guard), added I20 (`IXON`) and I21 (SS3 page
  keys), and corrected D11–D17 in the docs. A later consumer-readiness pass
  also fixed N02 (`EXIT_*` macros), N03 (bind cache invalidation), N04
  (stale `PixelShell` artifact) and N07 (out-of-range `Dezimal` conversions).
- The full build and all seven test binaries pass. The warning build reported
  **zero warnings**; all seven regression tests passed under
  AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer.
- Benchmarks were re-measured. Their tables are labelled as representative
  recorded runs, not exact reproducible constants.
- Two explicit frontend setups were added and built: `PixelWindow` for the SDL
  desktop window and `PixelScreen` for the framebuffer/TTY. `Pixel` remains the
  streams-shell + animation demo target. A real-TTY run of `PixelScreen` was
  not possible here, but starting it from a non-VT is now rejected before any
  `/dev/fb0` access (N06).
- The main documentation problems were **stale claims**, not broken fixes:
  text alpha, `Frame::style.cornerRadius`, `LifetimeToken` moves, header
  standalone-compilability, VS Code build scope, benchmark descriptions and
  numbers, shell help/builtin lists, input decoding and project layout.
- One earlier high-priority finding was resolved outside this audit: the demo
  in `example/main.cpp` was unreachable because `Pixel::Shell::sh()` was
  followed by `return 0;`. The current file runs the shell first and then the
  window demo.

## 3. FIXED verification matrix

Evidence is given as file:line at audit time. Line numbers move when headers
are edited; search by symbol where that happens.

### Core rendering / text

| ID | Evidence |
|---|---|
| C01 | `src/obj/text.hpp:884-890`, `src/obj/obj.hpp:51-65`, `src/UI/window.hpp:67-69,851-853`, `src/transformed.hpp:91-104`, `src/IO/screen.hpp:23-24,670-678` |
| C02 | `src/obj/obj.hpp:54-75,840-842,1313-1324` |
| C03 | `src/obj/obj.hpp:678-681,815-818,1427-1429,1493-1495` |
| C04 | `src/obj/obj2.hpp:1` (`#pragma once` present; README claim was stale) |
| C05 | `src/obj/obj.hpp:607-631` (smooth/non-smooth branches are exclusive) |
| C06 | `src/obj/text.hpp:39-61` (RAII `FcInit()` / `FcFini()`) |
| C07 | `include/color.hpp:182-184,203-205` (deprecated misspelled aliases) |
| C08 | `include/help.hpp:7-8` (`<cstdlib>`) |
| C09 | `src/transformed.hpp:123-143,413-419` (composite once in `flush()`) |
| C10 | `src/transformed.hpp:391-409,503-540` (premultiplied bilinear) |
| C11 | `src/obj/obj.hpp:635-668,1278-1305` (64-bit clipping) |
| C12 | `src/obj/obj.hpp:886-910,1099-1108` (radius rebuild after resize; `resetCircle()` derives radii from current bounds) |
| C13 | `src/obj/text.hpp:31-37,150-158,203-205,243-299,353-753` (recursive mutex, atomic preset) |

### UI / animation

| ID | Evidence |
|---|---|
| U01 | `src/UI/window.hpp:113-116` (copy deleted) |
| U02 | `src/UI/window.hpp:27-55,1162-1165` (ref-counted SDL video init) |
| U03 | `src/UI/window.hpp:744-795,801-809` (idempotent `create()`) |
| U04 | `src/UI/window.hpp:1038-1055` (null texture guard) |
| U05 | `src/UI/window.hpp:803-809` (full upload after pre-create render) |
| U06 | `src/UI/window.hpp:435-496,757-801,925-956` (resize recalibration, notify, mouse scale) |
| U07 | `src/UI/window.hpp:106-108,1171-1175,1188-1199`; `src/UI/frame.hpp:124-132`; `src/UI/button.hpp:111-145` |
| U08 | `src/UI/window.hpp:57-65,582,609,621,676-677` (full `from_chars`) |
| U09 | `src/UI/window.hpp:412-425` (dimension validation) |
| U10 | `src/UI/window.hpp:655-657,1052-1055` (presented-frame counter) |
| U11 | `src/UI/button.hpp:171-195` (transient state reset) |
| U12 | `src/UI/button.hpp:20-22`; `src/UI/window.hpp:1177-1178,1188-1199` (destructor clears the static default only when it points to that window) |
| U13 | `src/UI/button.hpp:204-238` (inverse-transform hit test) |
| U14 | `src/UI/frame.hpp:215-223` (`content.button` drawn) |
| U15 | `src/UI/frame.hpp:276-324` (rounded corner rasterisation) |
| U16 | `src/lifetime.hpp:30-38`; `src/UI/run.hpp:162-167` (fresh token, expired guard) |
| U17 | `src/UI/run.hpp:117-121,130-139,505-517,544-556` (const rejection) |
| U18 | `src/UI/run.hpp:186-194` (loop overshoot carried) |
| U19 | `src/UI/button.hpp:348-377` (rounded clipping) |
| U20 | `example/main.cpp:230-243` and `shell/shell.hpp:129-140` (same fixed 60 fps `chrono` step) |
| U21 | `src/UI/window.hpp:1059-1061,1082-1084,1171-1173` (null guards) |
| U22 | `src/bind.hpp:487-553,695-706`; `example/main.cpp:98-105` (persistent depth-ordered sync, attached label) |
| U23 | `src/UI/window.hpp:84-88,192-230`; `src/UI/button.hpp:50-51,468-469`; `shell/shell_view.hpp:1042` (AA vs. smoothResize) |
| U24 | `src/UI/window.hpp:1077-1080`; `src/UI/frame.hpp:174-177`; `src/bind.hpp:695-706` (sync before scale guards) |

### IO / framebuffer / control plane

| ID | Evidence |
|---|---|
| I01 | `src/IO/render.hpp:11` (`inline` object queue) |
| I02 | `src/IO/render.hpp:13-15` (`{x,y,1,1,color}`) |
| I03 | `src/IO/render.hpp:21-36` (64-bit extent checks) |
| I04 | `src/IO/screen.hpp:405-408,546-553` (`clear()` honours offsets) |
| I05 | `src/IO/screen.hpp:23-24,670-684` (alpha decoding/promotion) |
| I06 | `src/IO/screen.hpp:365-387` (byte-wise pack/unpack) |
| I07 | `src/IO/screen.hpp:767-785` (failed init logged as failure) |
| I08 | `src/IO/screen.hpp:330-338` (cache removed) |
| I09 | `src/IO/text.hpp:386-396,475-498` (UTF-8 validation) |
| I10 | `src/IO/text.hpp:560-585,588-609` (CSI parameters) |
| I11 | `src/IO/text.hpp:543-547` (byte pushback) |
| I12 | `src/IO/text.hpp:300-315` (`EINTR` retry) |
| I13 | `src/IO/text.hpp:632-690` (SIGPIPE mutex/refcount) |
| I14 | `src/IO/control.hpp:220-277,429-453,490-514` (copy outside lock, ticket) |
| I15 | `src/IO/control.hpp:677-700,712-727` (fd ownership until join) |
| I16 | `src/IO/control.hpp:987-1005` (mandatory `END`) |
| I17 | `src/IO/control.hpp:677-690,758-786` (50 ms poll + stop checks) |
| I18 | `src/IO/control.hpp:629-639,677-700` (no latched failure) |
| I19 | `src/IO/control.hpp:168-208,828-886` (percent encoding) |
| I20 | `src/IO/text.hpp:270-296` (`RawTerminal` clears/restores `IXON`); `benchmark/shell_test.cpp` |
| I21 | `src/IO/text.hpp:540-620` (SS3 parameter bytes → `PageUp` / `PageDown`); `benchmark/shell_test.cpp` |

### Shell / build

| ID | Evidence |
|---|---|
| S01 | `shell/shell_interpreter.hpp:345-398`; test `benchmark/shell_test.cpp:184-203` |
| S02 | `shell/shell_interpreter.hpp:664-678`; test `:209-231` |
| S03 | `shell/shell_lexer.hpp:110-123`; `shell/shell_interpreter.hpp:356-360`; test `:234-240` |
| S04 | `shell/shell_interpreter.hpp:709-744,988-1090`; test `:243-279` |
| S05 | `shell/shell_lexer.hpp:62-73,144-165`; `shell/shell_interpreter.hpp:1885-1896`; test `:282-298` |
| S06 | `shell/shell_parser.hpp:101-109,455-459`; test `:301-324` |
| S07 | `shell/shell_interpreter.hpp:1096-1148,1664-1689`; test `:327-346` |
| S08 | `shell/shell_view.hpp:231-248`; test `:349-370` |
| S09 | `shell/shell_view.hpp:446-463`; test `:1376-1381` |
| S10 | `shell/shell_interpreter.hpp:151-157`; test `benchmark/shell_test.cpp:373-380` |
| B01 | `CMakeLists.txt:3` (`LANGUAGES CXX`) |
| B02 | `CMakeLists.txt:40-52` (Fontconfig link dirs) |
| B03 | `CMakeLists.txt:21-36` (imported-target fallbacks) |
| B04 | `benchmark/shell_test.cpp:478-480,1284-1291` (correct labels) |

## 4. New findings and final status

Full IDs, status and wording are in `ISSUES.md` under "New findings from the
2026-11-30 audit".

| ID | Status | Summary | Evidence / note |
|---|---|---|---|
| N01 | FIXED | The shell's embedded window loop used `SDL_Delay(16)` while the example used exact `chrono` 60 fps. | `shell/shell.hpp:129-140` now mirrors `example/main.cpp:230-243`. |
| N02 | FIXED | `EXIT_SUCCESS` / `EXIT_FAILURE` were redefined unconditionally. | `include/pixel.hpp` now includes `<cstdlib>` and defines only `PIXEL_VERSION_*`. |
| N03 | FIXED | Attachment sync mutated child geometry without `invalidate()`; a static scene could stay stale. | `src/bind.hpp` bumps `geometryRevision()` only on real bounds/opacity changes; `Window::render()` includes it. Regression case added to `benchmark/bind_test.cpp`. |
| N04 | FIXED | `build/PixelShell` was a stale artifact; no `PixelShell` CMake target exists. | Binary removed from `build/`; `README.md` still states that no such target exists. |
| N05 | FIXED | Help and README disagreed about `;`. | `shell/shell_lexer.hpp:141-145` and `shell/shell_parser.hpp:164-176` treat `;` as a separator; help, README and tests now agree. |
| N06 | FIXED | `PixelScreen` could be started from a desktop terminal and write to `/dev/fb0`, disturbing the desktop (green flicker). | `example/main_screen.cpp` now requires a `/dev/ttyN` name via stdin, `SUDO_TTY` or sudo's stdin and exits before `screen.init()`. `VT_GETSTATE` was tried first but falsely rejected `sudo use_pty` on a real VT; both guard paths were then tested. |
| N07 | FIXED | Extreme finite `Dezimal` values threw at the `double` / `float` / `long long` boundary and aborted polygon rendering. | `include/Dezimal.hpp` now clamps out-of-range conversions to the target type's limits; `rasterizePolygon()` drops unusable vertices. Covered by `pixel_polygon_test`. |
| I20 | FIXED | Raw TTY `IXON` swallowed Ctrl-S. | `src/IO/text.hpp:280-290`; decoder test in `benchmark/shell_test.cpp`. |
| I21 | FIXED | SS3 `ESC O 5 ~` / `ESC O 6 ~` page keys were `Unknown`. | `src/IO/text.hpp:556-579`; decoder test in `benchmark/shell_test.cpp`. |

## 5. Documentation drift corrected

`README.md` had contradictory or stale text even where the code was already
fixed. These are D01–D17 in `ISSUES.md`; the most important corrections are
summarised here.

| ID | Old claim | Current documentation |
|---|---|---|
| D01 | `--fresh` clears the build directory; VS Code builds all targets | Cache reset only; `--target Pixel` builds just `main.cpp` |
| D02 | `example/main.cpp` is only the animation demo | Shell runs first; demo follows after `exit`/`quit`/Ctrl-C/EOF |
| D03 | `RGB_*` invisible for text; alpha-`0` promotion inconsistent | Alpha `0` is opaque everywhere; source-over is limited to compositing paths |
| D04 | `Frame::style.cornerRadius` has no rendering effect | It drives rounded rasterisation and content radii |
| D05 | `LifetimeToken(LifetimeToken&&)` transfers the token | It creates a fresh token; pre-move animations expire |
| D06 | Trait/static assert omitted Shape-derived types | `OBJ::Polygon` and other derived types are accepted; assert text quoted |
| D07 | Every header compiles standalone | `src/UI/button.hpp` needs `frame.hpp` first (verified with `-fsyntax-only`) |
| D08 | Stale medians, wrong window rows, conflicting `-O3` column | Representative recorded medians; window rows labelled cache-check-only; column provenance stated |
| D09 | Missing `control` topic/builtins, unsupported SS3 rows, wrong IDs/fields | Correct topics, `true`/`false`/`pixel`, global IDs, `rw` width, presented `frames`, SS3 row |
| D10 | Incomplete layout/limitations | Added `control.hpp`, `bind.hpp`, tests and docs; narrowed NaN/infinity warning |
| D11 | Embedded help described pipelines, `;`, IDs and shell window incorrectly | Matches the current parser, builtins, control registry and 900×490 chrono loop |
| D12 | Old build requirements and O0 ratios | CMake ≥3.24 for the script, pkg-config/POSIX headers, real include story, 4.72× / 4.86× |
| D13 | Simplified decimal/animation/transform claims | `precision()+4`, suffixed fields, decimal interpolation, `resetCircle()`, opacity fast path, actual `applyInverse()` check |
| D14 | Shell history/key docs were incomplete or stale | Native pipelines, parser-owned `;`, successful-parse history, SS3, `IXON`, both chrono loops |
| D15 | Performance and troubleshooting rows were stale | Fresh text/frame numbers; corrected U12, assert, invalidation, `applyInverse()` rows |
| D16 | Test/layout lists omitted the structured API; warnings claimed unverified | Lists `pixel_structured_api_test` and `structured_api.hpp`; warning/sanitizer checks now repeated |
| D17 | One ambiguous `Pixel` target for both display setups | Added `PixelWindow` / `PixelScreen`, two VS Code build tasks and the README "Two frontends" section; `Pixel` is documented as the demo target |
| — | Duplicate heading slugs `text`, `transforms-and-opacity`, `framebuffer-backend` | Performance subsections renamed; TOC links unchanged |
| — | "Every non-empty submitted line" recorded | Only lines that parse without error are recorded (`shell_interpreter.hpp:1892-1910`) |
| — | Stale U12 hint suggested clearing a dangling static default | Destructor clears it only when it points to the destroyed window; prefer `create(window)` |

## 6. Reproduction record

Commands actually run during the final pass (from the project root unless
noted):

```bash
# Full build
cmake -S . -B build -DPIXEL_BUILD_BENCHMARKS=ON
cmake --build build -j 4

# Explicit window/screen frontends
cmake --build build --target PixelWindow PixelScreen -j 4
# Build result: both targets linked successfully.

# Non-VT guard for PixelScreen (negative test)
./build/PixelScreen
# -> "PixelScreen needs a real Linux virtual console ..."
# -> exit 1; screen.init() and /dev/fb0 are never reached.

# sudo use_pty simulation on a VT (guard must accept)
script -qec 'SUDO_TTY=/dev/tty4 ./build/PixelScreen' /dev/null
# -> "Could not open /dev/fb0: Permission denied"
# -> guard passed; only the expected permission check failed.
#
# A genuine VT run is still not possible here:
#   tty -> "kein Terminal"
#   /dev/fb0 -> root:video 0660, not readable by this shell

# All regression tests
for t in pixel_bind_test pixel_dezimal_test pixel_polygon_test pixel_shell_test \
         pixel_window_regression pixel_render_scale_test pixel_structured_api_test; do
  ./build/$t
done
# All OK.

# Warning build (fresh directory)
cmake -S . -B /tmp/opencode/pixel-warn-build -DPIXEL_BUILD_BENCHMARKS=ON \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build /tmp/opencode/pixel-warn-build -j 4
# 0 warnings, all targets built.

# Sanitizer build and tests (fresh directory)
cmake -S . -B /tmp/opencode/pixel-asan-build -DPIXEL_BUILD_BENCHMARKS=ON \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build /tmp/opencode/pixel-asan-build -j 4
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1 \
  SDL_VIDEODRIVER=dummy ./pixel-asan-build/<test>
# All seven tests OK: no leaks, invalid accesses or UB reports.

# Header standalone check
for f in include/*.hpp src/*.hpp src/IO/*.hpp src/obj/*.hpp src/UI/*.hpp shell/*.hpp; do
  g++ -std=c++20 -fsyntax-only -I. -Iinclude -Isrc -I/usr/include/freetype2 \
      $(pkg-config --cflags sdl2 fontconfig) "$f"
done
# Result: all OK except src/UI/button.hpp (needs frame.hpp first).

# Benchmarks (representative recorded run; medians in README.md)
for b in pixel_primitives_bench pixel_text_bench pixel_window_bench \
         pixel_frame_bench; do (cd build && ./$b); done

# Markdown mechanics
python3 /tmp/opencode/mdcheck.py
# Balanced fences, no duplicate slugs, no broken links, no table issues.
```

One transient build failure was observed while the other tab was still editing:
`structured_api.hpp` called `Pixel::UI::retainSdlVideo()` although the function
lives in `Pixel::UI::detail`. That call was corrected before the final build.

Recorded benchmark medians (µs/op):

| Operation | Median | Range |
|---|---:|---:|
| `buffer clear 800x600` | 45.8 | 45.2–47.1 |
| `rectangle 200x200 opaque` | 65.6 | 64.5–67.7 |
| `circle 100x100 smooth=false` | 559.8 | 553.7–563.6 |
| `circle 100x100 smooth=true filled` | 908.4 | 894.5–919.8 |
| `circle 100x100 smooth=true outline` | 588.8 | 587.4–597.1 |
| `transform rotate45 scale1.5` | 1760.0 | 1751.3–1771.0 |
| `transform opacity0.5` | 1311.7 | 1302.8–1319.7 |
| `text first draw, size 18` | 390.0 | 367.9–414.5 |
| `text cached draw, size 18` | 57.4 | 56.9–58.6 |
| `text first draw, size 48` | 411.8 | 406.0–447.0 |
| `text cached draw, size 48` | 99.9 | 99.1–101.0 |
| `window clear 200x200 dirty` | 0.2 | 0.2–0.2 |
| `window clear full 800x600` | 0.1 | 0.1–0.2 |
| `window move 1px (two rects)` | 0.2 | 0.2–0.3 |
| `example-like frame, CPU draw+upload-list` | 0.2 | 0.2–0.2 |
| `example-like frame, animated redraw` | 3120.8 | 3114.4–3157.0 |

## 7. Deliberately not verified

The following claims remain open or are explicitly limited:

- N02, N03, N04 and N07 are closed in the later consumer-readiness pass; the
  corresponding regression cases run as part of `pixel_bind_test` and
  `pixel_polygon_test`.
- `PixelScreen` was built but not successfully run: this shell has no
  controlling TTY and cannot read `/dev/fb0`. Both guard paths were verified
  (non-VT rejection and simulated `SUDO_TTY=/dev/tty4` acceptance), but a
  genuine VT run is still outstanding. Never run it from a desktop terminal —
  that writes to `/dev/fb0` under the desktop (N06).
- The `-O0` comparison column is an earlier recording, now labelled as such;
  it was not re-run in the final pass.
- There is still no dedicated CMake sanitizer target or script; the flags above
  must be passed manually even though the checks themselves were repeated.

The mechanical Markdown checker reports no remaining problems: escaped pipes
and pipes inside code spans are no longer counted as table separators. Code
fences, TOC links, body anchors, duplicate slugs and issue-ID sequences are
clean.

## 8. Recommended next actions

1. Run `./build/PixelScreen` from a real TTY once to verify the end-to-end
   framebuffer path (`/dev/fb0` access, raw input, `renderTTY()`).
