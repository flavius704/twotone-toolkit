# TwoTone Application Toolkit (TT/AT)

A small C library for making programs with windows, on Linux and BSD, under X
and Wayland. It looks like early corporate software: two colours, hard shadows,
no greys. It is made for aged and industrial computers.

**State:** stage 1, in progress. The interface may still change.

## Building

Needed: a C99 compiler, CMake 3.16 or newer, and

| Option | Default | Needs |
|---|---|---|
| `TWOTONE_X` | on | `libX11` |
| `TWOTONE_WAYLAND` | on | `wayland-client`, `wayland-scanner`, `wayland-protocols`, `xkbcommon` |
| `TWOTONE_TRUETYPE` | on | the headers of `freetype2` and `fontconfig` |

At least one of X and Wayland must be on. FreeType and fontconfig are loaded when a
program asks for a system font for the first time; all others do not need them.

    cmake -B build
    cmake --build build
    ctest --test-dir build

With [fasm](https://flatassembler.net/) in the `PATH` (`fasm.x64` or `fasm`, tried with
1.73.32), the Calculator is also built from assembler, as `demo/calculator-fasm`. That
is only for x86-64. Where fasm does not run, assemble on Linux and link there:

    fasm demo/calculator.asm calculator.o
    cc -o calculator-fasm calculator.o -ltwotone

Its own code is 2126 bytes, and its texts and the table of buttons are 828 bytes. The
finished file is larger, 14 to 16 KB. The rest is what every program for a shared
library needs, and empty space that keeps code and data on separate pages.

To install it for yourself, with the Calculator, its icon and its entry in the menu:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --install build --prefix ~/.local

The entry in the menu works only if `~/.local/bin` is in the `PATH` of the desktop.

The checks that run before every merge: `tools/check-all.sh`

## Where things are

| | |
|---|---|
| `include/twotone.h` | the public interface |
| `src/` | the library |
| `demo/` | TwoTone Calculator (Sampler) and its icon, drawn by `tools/make-icon.py` |
| `docs/` | testing, event loops, measurements |
| `third_party/` | the source of the bundled font |

## Licence

MIT, see `LICENSE`. The bundled font is under the SIL Open Font License, see
`THIRD-PARTY-NOTICES.md`.
