#!/bin/bash
# Builds the Beef WASI preview1 runtime libraries (target wasm32-wasip1), the counterpart of
# build_wasi.bat. Needs wasi-sdk.
#
# Emits into IDE/dist (bin/ in an installed layout), the runtime each wasm32-wasip1 project links:
#   Beef<ver>RT32_wasi.a      optimized (-O2)
#   Beef<ver>RT32_wasi_d.a    debug (-O0 -g)
# WASI preview1 has no threads, so there is no pthread variant.
#
# The toolchain is the first of: $WASI_SDK_PATH, /opt/wasi-sdk, clang/clang++/llvm-ar on PATH (which
# must find a wasm32-wasip1 sysroot with wasi-libc and libc++: its own, or /usr/share/wasi-sysroot).
#
#   ./build_wasi.sh          build both
#   ./build_wasi.sh release  build the optimized one only
#   ./build_wasi.sh debug    build the debug one only
#   ./build_wasi.sh setup    stage the sources only
set -e
cd "$(dirname "$0")"

RTVER=042
LIBPATH=../bin
if [ -f ../BeefRT/rt/Chars.cpp ]; then
    LIBPATH=../IDE/dist
    # Staged into src/ rather than compiled in place, because the sources include each other
    # as "rt/..." and "BeefySysLib/..." relative to one root. The same staging as build_wasm.sh,
    # plus platform/wasi.
    mkdir -p src/rt src/BeefySysLib/platform/posix src/BeefySysLib/platform/wasm \
             src/BeefySysLib/platform/wasi src/BeefySysLib/util \
             src/BeefySysLib/third_party/utf8proc src/BeefySysLib/third_party/stb \
             src/BeefySysLib/third_party/putty
    cp ../BeefRT/rt/* src/rt/ 2>/dev/null || true
    cp ../BeefySysLib/*.h src/BeefySysLib/ 2>/dev/null || true
    cp ../BeefySysLib/Common.cpp src/BeefySysLib/
    cp ../BeefySysLib/platform/* src/BeefySysLib/platform/ 2>/dev/null || true
    cp ../BeefySysLib/platform/posix/* src/BeefySysLib/platform/posix/ 2>/dev/null || true
    cp ../BeefySysLib/platform/wasm/* src/BeefySysLib/platform/wasm/ 2>/dev/null || true
    cp ../BeefySysLib/platform/wasi/* src/BeefySysLib/platform/wasi/ 2>/dev/null || true
    cp ../BeefySysLib/util/* src/BeefySysLib/util/ 2>/dev/null || true
    cp ../BeefySysLib/third_party/utf8proc/* src/BeefySysLib/third_party/utf8proc/ 2>/dev/null || true
    cp ../BeefySysLib/third_party/stb/* src/BeefySysLib/third_party/stb/ 2>/dev/null || true
    cp ../BeefySysLib/third_party/putty/* src/BeefySysLib/third_party/putty/ 2>/dev/null || true
fi

[ "$1" = "setup" ] && { echo "SUCCESS (setup only)"; exit 0; }

case "$1" in
    "") KINDS="release debug" ;;
    release | debug) KINDS="$1" ;;
    *) echo "usage: $0 [release | debug | setup]" >&2; exit 1 ;;
esac

if [ -n "$WASI_SDK_PATH" ]; then
    if [ ! -x "$WASI_SDK_PATH/bin/clang++" ]; then
        echo "error: WASI_SDK_PATH is '$WASI_SDK_PATH', but it has no bin/clang++" >&2
        exit 1
    fi
    TOOLBIN="$WASI_SDK_PATH/bin/"
elif [ -x /opt/wasi-sdk/bin/clang++ ]; then
    TOOLBIN=/opt/wasi-sdk/bin/
else
    TOOLBIN=
fi
# Arrays, so a WASI_SDK_PATH with a space stays one word
CC=("${TOOLBIN}clang" --target=wasm32-wasip1)
CXX=("${TOOLBIN}clang++" --target=wasm32-wasip1)
AR="${TOOLBIN}llvm-ar"
# Where distros (Arch, for one) install wasi-libc, which their clang doesn't look in by itself
if [ -z "$TOOLBIN" ] && [ -d /usr/share/wasi-sysroot ]; then
    CC+=(--sysroot=/usr/share/wasi-sysroot)
    CXX+=(--sysroot=/usr/share/wasi-sysroot)
fi

if ! printf '#include <unistd.h>\n#include <algorithm>\n' | "${CXX[@]}" -x c++ -fsyntax-only - 2>/dev/null || ! command -v "$AR" >/dev/null; then
    echo "error: no usable wasi-sdk: set WASI_SDK_PATH to a wasi-sdk install (https://github.com/WebAssembly/wasi-sdk)," >&2
    echo "  install it to /opt/wasi-sdk, or put a clang/clang++/llvm-ar on PATH that can compile C and C++ for" >&2
    echo "  wasm32-wasip1 (wasi-libc and libc++, in its default sysroot or in /usr/share/wasi-sysroot)" >&2
    exit 1
fi

# Relative to an obj/<kind> directory
C_SOURCES="../../src/rt/zmij.c ../../src/BeefySysLib/third_party/utf8proc/utf8proc.c \
../../src/BeefySysLib/third_party/putty/wildcard.c"
CXX_SOURCES="../../src/rt/Chars.cpp ../../src/rt/Math.cpp ../../src/rt/Object.cpp ../../src/rt/Thread.cpp \
../../src/rt/Internal.cpp ../../src/BeefySysLib/platform/wasi/WasiCommon.cpp \
../../src/BeefySysLib/Common.cpp ../../src/BeefySysLib/util/String.cpp ../../src/BeefySysLib/util/Hash.cpp \
../../src/BeefySysLib/util/UTF8.cpp"
INCLUDES="-I../../src/ -I../../src/BeefySysLib -I../../src/BeefySysLib/platform/wasi"
# Single-threaded and without exceptions or RTTI. No -pthread, so atomics and thread-locals compile to plain
# memory accesses and the module needs no shared memory
COMMON_FLAGS="-DBF_DISABLE_FFI -fno-exceptions -Wno-multichar -Wno-invalid-offsetof"
CXX_FLAGS="-fno-rtti"

for KIND in $KINDS; do
    if [ "$KIND" = "debug" ]; then FLAGS="-O0 -g"; SUFFIX="_d"; else FLAGS="-O2"; SUFFIX=""; fi

    # Each kind has its own objects, apart from build_wasm.sh's
    OBJDIR="obj/wasi$SUFFIX"
    rm -rf "$OBJDIR"
    mkdir -p "$OBJDIR"
    (
        cd "$OBJDIR"
        "${CC[@]}" $C_SOURCES $INCLUDES $FLAGS $COMMON_FLAGS -c
        "${CXX[@]}" $CXX_SOURCES $INCLUDES $FLAGS $COMMON_FLAGS $CXX_FLAGS -c
    )

    LIB="$LIBPATH/Beef${RTVER}RT32_wasi${SUFFIX}.a"
    rm -f "$LIB"
    "$AR" rcs "$LIB" "$OBJDIR"/*.o
done

echo "SUCCESS!"
