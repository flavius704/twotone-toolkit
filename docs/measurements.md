# Measurements

HANDOFF section 11, on the owner's PC unless it says otherwise. "Idle" counts
how often the process was scheduled again, with `test_wait 60` and
`test_loop 60`.

## M2, 2026-12-28

| | X (Xvfb) | Wayland (Sway) |
|---|---|---|
| Wake-ups in 60 seconds idle, waiting in `tt_wait()` | 0 | 0 |
| Wake-ups in 60 seconds idle, waiting in an own `poll()` loop | 0 | 0 |

## M3, 2026-12-28

The Calculator in C, X-only build without TrueType (`tools/measure.sh 60`), on
Xvfb. Other processes made the first number vary between 3.6 and 8.8 ms.

| | Goal | Measured |
|---|---|---|
| Own memory of the Calculator (private) | under 2 MB | 676 KB |
| `libtwotone.so`, stripped, without font data | under 150 KB | 85 KB (with it 215 KB) |
| Start to visible window | under 100 ms | 9 ms, at most 13 ms |
| Wake-ups in 60 seconds idle | 0 | 0 |
| Lines without font data and tests | about 6,000 | 5,375 |

A real X server with a screen adds its own time to the start. That was not
measured.
