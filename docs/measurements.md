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

## M4 and M6, 2026-12-29

The Calculator in C and the Parts Sampler, X-only build of type Release, on Xvfb
(`tools/measure.sh 60`). M6 has all parts. Its build includes TrueType, which is
loaded only when a program asks for a font of the system.

| | Goal | M4 | M6 |
|---|---|---|---|
| Own memory of the Calculator (private) | under 2 MB | 684 KB | 950 to 1,050 KB |
| Start of the Calculator to visible window | under 100 ms | 8.0 ms, at most 12.1 ms | 9.3 ms, at most 11.1 ms |
| Calculator in C, stripped | | 22,776 bytes | 22,776 bytes |
| Own memory of the Parts Sampler (private) | under 3 MB | | 1,948 KB |
| Start of the Parts Sampler to visible window | | | 55 ms, at most 60 ms |
| Wake-ups in 60 seconds idle, both programs | 0 | 0 | 0 |
| Lines without font data and tests | about 6,000 | 5,653 | 18,196 |

The memory of the same program differs from start to start; the range is from eight starts.

Also no wake-ups in 60 seconds, on X and on Wayland: a window with a text cursor,
and an open file chooser.

`libtwotone.so` in M6, stripped, without its 131 to 133 KB of font data. The goal
is under 250 KB:

| Build type | X | X and Wayland |
|---|---|---|
| MinSizeRel | 193 KB | 235 KB |
| RelWithDebInfo (`-O2`) | 242 KB | **291 KB** |
| Release (`-O3`) | **297 KB** | **351 KB** |

Those over the goal are in bold. 1 KB is 1,000 bytes there.

On X, a table with 10,000 rows and five columns opens in about 0.2 seconds. The
file chooser shows a folder with 5,000 files in 0.04 seconds, and one with 50,000
in under a second.

## Why the Calculator grew, 2026-12-29

It uses none of the parts that came after M4, and still its private memory grew. All of
these were measured on the same day, one after the other, three starts each (X only,
type Release if nothing else is said):

| | Private | of which not from files |
|---|---|---|
| with the library of M4 | 524 to 528 KB | 296 to 300 KB |
| with the library now | 728 to 748 KB | 308 KB |
| with the library now, MinSizeRel | 620 to 640 KB | 308 to 312 KB |

So the memory that is really its own grew by about 10 KB. The other 200 KB are pages of
`libtwotone.so`, which is larger. The system reads them from the file, drops them when
memory is short, and keeps them only once for all programs that use the library. They
count as private only because no second program was running. There is nothing in it to
repair; who wants it smaller builds with `MinSizeRel`.

The numbers of M4 and M6 above, 684 KB and 950 to 1,050 KB, are from another day. How much
of the system's own libraries counts as private depends on what else is running, so
only numbers from the same hour can be compared. `tools/measure.sh` now prints both.
