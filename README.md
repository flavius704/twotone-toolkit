# TwoTone Application Toolkit (TT/AT)

A small C library for programs with windows, on Linux, the BSDs and GNU/Hurd, under X11
and Wayland. Two colours, hard shadows, no greys.

![The TwoTone samplers on FreeBSD with twm](docs/pictures/freebsd-twm.png)

It looks like software from around 1990 and is made for legacy computers or
low-performance hardware such as the Raspberry Pi.

- **Small.** Five copies of the sample calculator need about 30 to 50 % less memory than five
  copies of `xcalc`. A program that waits uses no processor time.
- **Clear.** Everything is drawn in ink and paper. Every state has its own shape, so nothing
  depends on telling two shades apart.
- **For mouse, keyboard and finger.** Each part works with any one of them alone. Only writing
  text and choosing several rows need the keyboard, and the menu of a picture or a label needs the
  mouse or a finger.
- **Not only for C.** The interface is one header of plain functions, with no callbacks and no
  macros you must use. Any language that can call C can use it, down to assembler: the
  calculator exists in fasm too, in about 3 KB of its own code and data.
- **X11 and Wayland in one program.** Either can be left out when building.

**State:** not released yet. It works and is tested, but the interface may still change.

## A whole program

```c
#include <twotone.h>

int main(void)
{
    tt_event event;
    int window, button;

    if (tt_init(TT_API_1) < 0)
        return 1;
    window = tt_window("Hello", TT_COLOURS_2);
    tt_label(window, "This is a window.");
    button = tt_button(window, "Close");
    tt_show(window);
    while (tt_wait(&event, -1) > 0)
        if (event.type == TT_EVENT_CLOSE ||
            (event.type == TT_EVENT_PRESS && event.item == button))
            break;
    tt_quit();
    return 0;
}
```

This is `examples/hello.c`. It is built with

    cc hello.c -o hello $(pkg-config --cflags --libs twotone)

[The manual](docs/manual.md) begins with it and explains every function. `examples/` has a larger
program, the same one in C, C++, Python and Rust.

## What it has

| | |
|---|---|
| Structure | windows, dialogs, tool windows, menus in menus, panels, scrolled areas, pages with tabs, tabs for documents, grids |
| Choices | buttons, checkboxes, options, drop-down lists, sliders, progress bars |
| Text | labels, fields, passwords, numbers, text areas for files of any size; dead keys, compose key, clipboard |
| Data | lists, tables that can be sorted, logs, pictures in two or all colours |
| Asking | messages, questions for a line, a file or a folder, context menus, a line of help |

`twotone-parts-sampler` shows every part.

## What it is not

- Not for Windows or macOS.
- Not themeable. The user chooses two colours, and that is all.
- Not yet for text that runs from right to left, or whose letters join.
- Not yet for Chinese, Japanese or Korean. The built-in font has Latin, Greek and Cyrillic
  letters, and only buttons can use another one.

## Building

You need a C99 compiler, CMake 3.16 or newer, `pkg-config`, and what the options ask for:

| Option | Default | Needs |
|---|---|---|
| `TWOTONE_X` | on | `libX11` |
| `TWOTONE_WAYLAND` | on | `wayland-client`, `wayland-scanner`, `wayland-protocols`, `xkbcommon` |
| `TWOTONE_TRUETYPE` | on | the headers of `freetype2` and `fontconfig` |
| `TWOTONE_CUPS` | on | `libcups`, for the small program `twotone-print`; without it, there is no `tt_print()` |

At least one of X and Wayland must be on. FreeType and fontconfig are loaded only when a
program asks for a system font. The font Terminus is built in.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --build build --target test
    cmake --install build --prefix ~/.local

The last line also installs the two samplers with their icons and menu entries. They appear in
the menu only if `~/.local/bin` is in the `PATH` of the desktop.

`-DCMAKE_BUILD_TYPE=MinSizeRel` gives the smallest library. Without a build type, `CFLAGS` alone
decide; if there are none either, it is a `Release` build.

### The calculator in assembler

With [fasm](https://flatassembler.net/) in the `PATH` (`fasm.x64` or `fasm`, tried with 1.73.32),
`demo/calculator-fasm` is built as well, on x86-64 only. Where fasm does not run, assemble on
Linux and link there:

    fasm demo/calculator.asm calculator.o
    cc -o calculator-fasm calculator.o -ltwotone

Its code is 2158 bytes, and its texts, icon and table of buttons are 956 bytes. The finished file
has 14 to 16 KB. The rest is what every program for a shared library needs, and empty space that
keeps code and data on separate pages.

## Colours

Black on white, if nothing else is said. The user chooses the two colours for all programs in the
first line of `~/.config/twotone/colours` (or `$XDG_CONFIG_HOME/twotone/colours`):

    green on black

The names are `black`, `white`, `green` and `amber`. Every other colour is written like `#33FF33`.
The variable `TT_COLOURS` does the same for a single program, and comes first:

    TT_COLOURS="amber on black" twotone-calculator-sampler

A program reads this when it starts. What cannot be read, or is the same colour twice, is ignored.
Programs cannot change it: the colours belong to the user.

A program can declare a window in full colour. Then it can show colour pictures and give single
parts a pair of colours of their own, such as a red button. Everything else stays as the user has
chosen.

## Icons

On X, a program gives its windows a two-colour icon with `tt_set_icon()`. Without one, they get the
snail, the mascot of TwoTone (`docs/snail.pbm`).

On Wayland the desktop takes the icon from the file `ID.desktop`, with the ID from
`tt_set_application()`. A program for both needs that file too. There are two examples in `demo/`.

## Where it runs

Tested in December 2026:

| System | Compiler | X | Wayland |
|---|---|---|---|
| Linux (Gentoo), x86-64 | gcc 15, clang | yes | yes, Sway 1.11 |
| FreeBSD 15.2, x86-64 | clang 21 | yes | yes, Sway 1.12 |
| OpenBSD 8.0, x86-64 | clang 22 | yes | yes, Sway 1.12 |
| NetBSD 11.1, x86-64 | gcc 12 | yes | not tested |
| FreeBSD 14.0, armv7 (Raspberry Pi 2) | clang 16 | yes, without a screen | not tested |
| GNU/Hurd (Debian), x86-64 | gcc 15 | yes, with one limit | not tested |

Where Wayland was not tested, the library was built without it, and fewer than half of the tests
apply. The BSDs on x86-64 and the Hurd ran in virtual machines, where the samplers were also used
by hand under twm, fvwm, ctwm and IceWM.

Not tried yet: 32-bit x86 (it compiles), 64-bit ARM, screens with one bit per pixel, and a real
touch screen.

![The TwoTone samplers on GNU/Hurd](docs/pictures/hurd.png)

*GNU/Hurd. Yes, really.*

## Known limits

The ones you are most likely to meet:

- **Sway can take the keyboard away** from a window when another becomes active while a menu is
  open. Going to another window and back returns it. In our tests KWin never did this.
- **On X, an open menu holds the mouse.** If a program hangs at that moment, other programs get no
  clicks until it is ended.
- **On X, an input method that hangs** also stops the program, as with every program that uses Xlib
  for this.
- **On the Hurd,** a program must call `tt_unwatch()` before it closes a file that it watches, until
  the system has a glibc with the repair of 27 December 2026.

All of them, with causes and links: [docs/known-limits.md](docs/known-limits.md)

## Where things are

| | |
|---|---|
| `include/twotone.h` | the public interface |
| `src/` | the library |
| `examples/` | small programs in C, C++, Python and Rust, which a test builds and uses |
| `demo/` | the calculator and the parts, as samplers, and two mock-ups of larger programs |
| `docs/` | the manual, event loops, testing, measurements, known limits |
| `packaging/gentoo/` | a package for Gentoo, always of the newest state |
| `tools/check-all.sh` | all checks that must pass before a merge |
| `third_party/` | the source of the bundled font |

## Licence

MIT, see `LICENSE`. The bundled font is under the SIL Open Font License, see
`THIRD-PARTY-NOTICES.md`.
