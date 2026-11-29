#!/bin/sh
# POSIX sh: works with dash, bash and the shell VS Code uses on Linux.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build="$root/build"

if command -v ninja >/dev/null 2>&1; then
    gen=Ninja
    prog=$(command -v ninja)
elif command -v make >/dev/null 2>&1; then
    gen="Unix Makefiles"
    prog=$(command -v make)
else
    echo "ERROR: neither ninja nor make found in PATH" >&2
    exit 1
fi

# --fresh removes a stale cache that may still point to /usr/bin/gmake.
cmake -S "$root" -B "$build" --fresh \
    -G "$gen" \
    -DCMAKE_MAKE_PROGRAM="$prog" \
    -DPIXEL_BUILD_BENCHMARKS=ON
