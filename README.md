# TwoTone Application Toolkit (TT/AT)

A small C library for making programs with windows, on Linux and BSD, under X
and Wayland. It looks like early corporate software: two colours, hard shadows,
no greys. It is made for aged and industrial computers.

**State:** stage 1, in progress. The interface may still change.

It has:

| | |
|---|---|
| Structure | windows, dialogs, menus, panels, scrolled areas, pages with tabs, grids |
| Choices | buttons, checkboxes, options, drop-down lists, sliders, progress bars |
| Text | labels, fields, passwords, numbers, text areas; dead keys, compose key, clipboard |
| Data | lists, tables that can be sorted, logs, pictures in two or all colours |
| Asking | messages, questions for a line, a file or a folder, context menus, a line of help |

All of them can be used with a pointer, with the keyboard and with a finger. The interface
is one header of plain C functions, `include/twotone.h`, that any language can call. The
program `demo/twotone-parts-sampler` shows every part.

## Writing a program

[docs/manual.md](docs/manual.md) begins with a window in 20 lines and explains every function. The
folder `examples/` has the same small program in C, C++, Python and Rust, and one in Python that
waits in the event loop of asyncio.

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

Its own code is 2158 bytes, and its texts, its icon and the table of buttons are 956 bytes. The
finished file is larger, 14 to 16 KB. The rest is what every program for a shared
library needs, and empty space that keeps code and data on separate pages.

The usual build types of CMake work as always, for example
`-DCMAKE_BUILD_TYPE=MinSizeRel` for the smallest library. Without a build type, `CFLAGS`
alone decide; if there are none either, it is a `Release` build.

To install it for yourself, with the two samplers, their icons and entries in the menu:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --install build --prefix ~/.local

The entries in the menu work only if `~/.local/bin` is in the `PATH` of the desktop.

## The icon of a program

On X a program gives its windows an icon with `tt_set_icon()`: a picture of two colours, which
is shown in the colours of the user. Without one, it is the snail, the mascot of TwoTone
(`docs/snail.pbm`). Under Wayland, windows have no icons of their own: there the desktop takes
it from the file `ID.desktop`, with the ID from `tt_set_application()`. So a program for both
needs that file, too. The two in `demo/` are examples.

The checks that run before every merge: `tools/check-all.sh`

## Colours

Everything is drawn with two colours, ink and paper: black on white, if nothing else is
said. You choose them for all programs in the first line of `~/.config/twotone/colours`
(or `$XDG_CONFIG_HOME/twotone/colours`):

    green on black

The names are `black`, `white`, `green` and `amber`. Every other colour is written like
`#33FF33`. The variable `TT_COLOURS` says the same for a single program, and comes first:

    TT_COLOURS="amber on black" twotone-calculator-sampler

A program reads this when it starts. What cannot be read, or is the same colour twice,
counts as if it was not there. Programs have no function to change it.

A program that declared a window in full colour can show pictures in it, and give single
parts a pair of their own, such as a red button. The rest stays as you have chosen, and so
does every part that is disabled.

## Where it runs

The tests were run on these systems, in December 2026:

| System | Compiler | X | Wayland |
|---|---|---|---|
| Linux (Gentoo), x86-64 | gcc 15, clang | yes | yes, Sway 1.11 |
| FreeBSD 15.2, x86-64 | clang 21 | yes | yes, Sway 1.12 |
| OpenBSD 8.0, x86-64 | clang 22 | yes | yes, Sway 1.12 |
| NetBSD 11.1, x86-64 | gcc 12 | yes | tested with X only |
| FreeBSD 14.0, armv7 (Raspberry Pi 2) | clang 16 | yes, without a screen | tested with X only |
| GNU/Hurd (Debian), x86-64 | gcc 15 | yes, apart from the limit below | tested with X only |

"Tested with X only" means that the library was built without Wayland there. The tests in which
Sway plays the desktop, with its windows, clicks and keys, need Wayland, so they did not run
either, and there are fewer than half as many tests as on the others.

The four systems on x86-64 that are not Linux were virtual machines, and there the samples were
also used by hand on the real X server, with twm, fvwm, ctwm and IceWM. For 32-bit x86 the
library was only compiled. 64-bit ARM and screens with one bit per pixel were not tried.

## Known limits

- **The Hurd: a watched file that was closed.** If a program closes a descriptor without
  calling `tt_unwatch()` first, `poll()` in glibc does not report it, and without a time limit
  it never returns: the program hears nothing any more. Repaired on 27 December 2026 in
  [hurdkit/glibc, pull request 22](https://github.com/hurdkit/glibc/pull/22), so it depends on
  the glibc of the system. Our test `test_closed` expects the fault there until then.
- **X: a lost server.** A program can connect again as often as it likes. No open file stays
  behind. But if a text field had the keyboard, Xlib's input method keeps about 400 KB each
  time (35 KB in the language "C"): closing it would need an answer from the server that is
  gone.
- **X: an input method that hangs, or ends in the middle of a question.** Xlib waits for its
  answer without a limit, and the program with it, like every program that uses Xlib for
  this. If the X server is lost meanwhile, the wait ends.
- **X: an open menu holds the mouse,** so that a click beside it closes it. If the program
  hangs at that moment, no other program gets clicks until it is ended. The keyboard is
  never taken.
- **Sway 1.11 under Wayland: a window without the keyboard.** If another window becomes the active
  one while a menu is open, by a command or a key of Sway, Sway can take the keyboard away and
  not give it back, although it shows the window as active. Clicking into it hardly ever helps
  (once in 34 cases), going to another window and back does. A program cannot ask for the
  keyboard. We have seen the same once with a single window, when one menu followed another at
  once. In KWin 6.6 the same test never lost it.
- **Sway 1.12, programs that use X:** now and then Sway does not show a window that is there,
  whichever program opened it. Two faults of wlroots, both repaired since, but not in every
  release: [Sway issue 9316](https://github.com/swaywm/sway/issues/9316), repaired in
  [commit 08a9f9f1](https://gitlab.freedesktop.org/wlroots/wlroots/-/commit/08a9f9f14fc8fd173d1768588699d2e152b6cde6),
  which we met on OpenBSD; and while Sway is starting,
  [merge request 5520](https://gitlab.freedesktop.org/wlroots/wlroots/-/merge_requests/5520),
  which is not in 0.20.3. Under Wayland itself it does not happen.

## Where things are

| | |
|---|---|
| `include/twotone.h` | the public interface |
| `src/` | the library |
| `demo/` | TwoTone Calculator (Sampler) and TwoTone Parts (Sampler), with icons drawn by `tools/make-icon.py`; two mock-ups of larger programs, a long form and the screen of a machine |
| `docs/` | the manual, event loops, testing, measurements |
| `examples/` | small programs in C, C++, Python and Rust, that are built and used by a test |
| `third_party/` | the source of the bundled font |

## Licence

MIT, see `LICENSE`. The bundled font is under the SIL Open Font License, see
`THIRD-PARTY-NOTICES.md`.
