# Testing

`tools/check-all.sh` runs everything that has to pass before a merge. It needs
gcc, clang, fasm, Python 3, Xvfb and Sway, for pictures of Sway's screen `grim`, and for the
desktops in X IceWM, twm, `setxkbmap`, `xclip` and `libXtst`. No program needs any of this.

`ctest --test-dir build` (CMake 3.20 or newer) runs the tests of one build. Tests whose server is
not installed are reported as skipped. `check-all.sh` does not accept that.

## Servers without a screen

`tests/with-server.sh KIND COMMAND...` starts a server for one command and stops
it afterwards. The desktop of the user is never touched.

| KIND | Server | For |
|---|---|---|
| `x` | Xvfb | the X carrier alone, without a window manager |
| `icewm` | Xvfb with IceWM | the X carrier with a window manager, a user and a clipboard |
| `twm` | Xvfb with twm | the same on a desktop that ignores modern hints; the keyboard follows the pointer |
| `wayland` | Sway, headless | the Wayland carrier |
| `xwayland` | Sway with Xwayland | the X carrier as most people with Wayland meet it |

The tests called `drive_…` use a program as a person would. `tests/desktop.py` gives them windows, a
user and pictures of the screen, the same on each desktop. Behind it is `tests/sway.py`, where
`tests/inject` sends the pointer and the keys, or `tests/xdesktop.py`, where XTEST does.

Sway sometimes loses a window of X (docs/known-limits.md). So only a few tests run there with X, and
when a window is missing, they have it shown again and say so. On the X server alone nothing is
shown again: there, a missing window is a failure.

## Our own title bar

Sway offers server-side title bars, so TT/AT would never draw its own there.
With `TT_OWN_TITLE=1` it behaves on Wayland as if the server offered none, as on
GNOME. This variable is only for tests.

## Colours

The tests see neither the colours nor the settings of whoever runs them.
`tests/drive_scheme.py` uses the Parts Sampler in several schemes, and every pixel has to
be ink or paper at the same places as in black on white.

Xvfb does not start with one bit for each pixel, so that kind of display is not tested.

## The Calculator

`demo/keys.txt` is the table that every version of the Calculator has to pass.
`tests/check_calculator.py PROGRAM demo/keys.txt [COUNT] [SEED]` checks it, and
then compares COUNT random key sequences with a second calculator in Python that
uses exact fractions. `tests/drive_calculator.py` uses the window with the mouse
alone and with the keyboard alone, and looks at the pixels of the display.

There are two versions, in C and in fasm, and both have to pass all of this. In
addition, `tests/compare_calculators.py` gives both the same random keys, and
`tests/same_look.py` uses both in the same way and compares the whole screen.

## System fonts

`test_system_font` uses whatever fonts the system has, so it compares letters with
each other and not with stored pictures. For the eye:

    tests/draw_fonts 2 "Liberation Sans" "DejaVu Sans" > sheet.pbm

fontconfig keeps 320 bytes until the program ends. With AddressSanitizer, set
`LSAN_OPTIONS=suppressions=tests/leaks.txt`; `check-all.sh` does.

## Longer runs

`tools/check-random.sh SECONDS [SEED]` runs four random testers side by side
under the sanitizers: random calls on X and Wayland (`random_program`), and
random clicks, keys and sizes for the Calculator on both (`monkey.py`). At each
milestone: 3600. `tools/measure.sh` prints the numbers for `measurements.md`.

`tests/between.py` stands between a program and Sway and adds keyboard events that
other servers send and Sway does not. `drive_between.py` uses it.

`test_wait SECONDS` and `test_loop SECONDS` are idle for that long and count how
often they were woken. At each milestone: 60.
