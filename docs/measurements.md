# Measurements

The goals for stage 1, on the owner's PC unless it says otherwise. "Idle" counts
how often the process was scheduled again, with `test_wait 60` and
`test_loop 60`.

## M2, 2026-12-28

| | X (Xvfb) | Wayland (Sway) |
|---|---|---|
| Wake-ups in 60 seconds idle, waiting in `tt_wait()` | 0 | 0 |
| Wake-ups in 60 seconds idle, waiting in an own `poll()` loop | 0 | 0 |

## M3, 2026-12-28

The Calculator in C, X-only build without TrueType (`tools/measure.sh 60`), on
Xvfb, at the end of M3.

| | Goal | Measured |
|---|---|---|
| Own memory of the Calculator (private) | under 2 MB | 740 KB |
| `libtwotone.so`, stripped, without font data | under 150 KB | 89 KB (with it 219 KB) |
| Start to visible window | under 100 ms | 4.3 ms (middle of 11), at most 6.8 ms |
| Wake-ups in 60 seconds idle | 0 | 0 |
| Lines without font data and tests | about 6,000 | 5,587 |

The private memory was between 556 and 740 KB on that day with nearly the same
code. Parts of the system's libraries count as private while no other program
uses them, so the highest number is the honest one.

A real X server with a screen adds its own time to the start. That was not
measured.
