# Testing

`tools/check-all.sh` runs everything that has to pass before a merge. It needs
gcc, clang, Python 3, Xvfb and Sway, and for pictures of the screen `grim`.

`ctest --test-dir build` runs the tests of one build. Tests whose server is not
installed are reported as skipped. `check-all.sh` does not accept that.

## Servers without a screen

`tests/with-server.sh KIND COMMAND...` starts a server for one command and stops
it afterwards. The desktop of the user is never touched.

| KIND | Server | For |
|---|---|---|
| `x` | Xvfb | the X carrier alone, without a window manager |
| `wayland` | Sway, headless | the Wayland carrier |
| `xwayland` | Sway with Xwayland | the X carrier with a real window manager |

In Sway, `tests/inject` sends real pointer and keyboard events, and
`tests/sway.py` finds windows and takes pictures.

## Our own title bar

Sway offers server-side title bars, so TT/AT would never draw its own there.
With `TT_OWN_TITLE=1` it behaves on Wayland as if the server offered none, as on
GNOME. This variable is only for tests.

## Longer runs

`test_wait SECONDS` and `test_loop SECONDS` are idle for that long and count how
often they were woken. At each milestone: 60.
