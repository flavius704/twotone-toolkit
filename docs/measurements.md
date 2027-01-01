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

## Own memory and shared code, 2026-12-29

From here on, memory is measured with two of the same program running, and told apart:

- **Own memory** (`Private_Dirty`): what each program has for itself.
- **Shared code**: read from files, and there only once for all programs that use it. Most of
  it is the C library and libX11, which nearly every program uses.

X only, type Release if nothing else is said, from two runs of `tests/measure` each:

| | Own memory | Shared code | of which `libtwotone.so` |
|---|---|---|---|
| Calculator, with the library of M4 | 296 KB | 2,770 to 2,980 KB | 200 KB |
| Calculator, now | 308 KB | 2,960 to 2,980 KB | 404 KB |
| Calculator, now, MinSizeRel | 310 KB | 2,890 to 2,980 KB | 310 KB |
| Parts Sampler, now | 1,048 KB | 3,000 to 3,210 KB | 415 KB |

So the Calculator grew by 12 KB of its own since M4. The rest of what was seen before, "684 KB"
in M4 and "950 to 1,050 KB" in M6, was the larger library: with only one program running,
the system counts it as private. Who wants it smaller builds with `MinSizeRel`.

## M7, 2026-12-29

The same measurement at the end of M7 (`tools/measure.sh 30`, X only, Xvfb, two running).

| | Calculator | Parts Sampler |
|---|---|---|
| Own memory | 324 KB | 1,052 KB |
| Shared code | 3,004 KB | 3,000 KB |
| Start to visible window (middle of 11) | 4 to 5 ms | 39 to 58 ms, on a busy computer |
| Wake-ups in 30 seconds idle | 0 | 0 |

`libtwotone.so` is 441 KB, 307 KB without the font. 19,039 lines without font data and tests.

## Other systems, 2026-12-29

A Raspberry Pi 2 (four Cortex-A7 cores, 1 GB) with FreeBSD 14 for armv7, X only, type Release,
clang 16, on Xvfb:

| | |
|---|---|
| Start of the Calculator to visible window | 50 ms, at most 53 ms |
| Start of the Parts Sampler to visible window | 275 ms, at most 304 ms |
| Memory in use, Calculator (all, with shared code) | 3,432 KB |
| of that in pages that can be written | 484 KB |
| the same, Parts Sampler | 4,620 KB, 1,668 KB |
| `libtwotone.so`, not stripped | 436 KB |

FreeBSD does not tell own and shared memory apart as Linux does, so these numbers are not the
same as the ones above.

Without input, the Parts Sampler and the Calculator in assembler used no processor time in 60
seconds on FreeBSD 15.2, OpenBSD 8.0 and NetBSD 11.1.

## Compared with xcalc, 2026-12-29

Memory of one and of five copies, in KB. X only. `xcalc` is a scientific calculator with more
buttons than ours.

| System | Ours, 1 | Ours, 5 | xcalc, 1 | xcalc, 5 | Five of ours need less by |
|---|---|---|---|---|---|
| Linux, x86-64 | 856 | 2,419 | 1,959 | 5,029 | 52 % |
| FreeBSD 15.2 | 476 | 3,208 | 708 | 5,128 | 37 % |
| OpenBSD 8.0 | 980 | 5,004 | 1,616 | 7,900 | 37 % |
| NetBSD 11.1 | 700 | 3,484 | 1,188 | 5,136 | 32 % |
| Raspberry Pi 2, FreeBSD 14 | 728 | 3,192 | 896 | 4,512 | 29 % |
| GNU/Hurd | 512 | 2,048 | 768 | 3,840 | 47 % |

On Linux it is the memory of the programs with their share of what they have in common (PSS). On
the others it is how much less memory the system had free, the middle of five rounds, with what the
kernel and the X server need for the windows. So compare only within one row. The Hurd counts in
steps of 256 KB.

## Sorting by language, 2026-12-29

One column of a table with short names, in Lithuanian or English (American):

| | Rows | Before | With prepared keys | Memory while it sorts |
|---|---|---|---|---|
| Owner's PC | 100,000 | 1.2 to 1.4 s | 0.25 s | 14.5 MB |
| Raspberry Pi 2 | 10,000 | 1.1 s | 0.3 s | 2.2 MB |
| Raspberry Pi 2 | 100,000 | 13.7 s | 3.3 s | 20 MB |

Without enough memory for the keys it takes as long as before, with the same result.

Since 2027-01-02 the file window sorts the numbers in names by their value. On the owner's PC,
10,000 names with two numbers each take 15 ms of processor time instead of 10, and 100,000 take
170 ms instead of 115. Where the system does not know the language there are no keys: 66 ms instead
of 28, and 0.5 s instead of 0.3 to 0.4.

## Text areas with large texts, 2026-12-30

`tools/measure-large.sh BUILD x|wayland` on the owner's PC. The window has 900 x 700 pixels.
Milliseconds from the action until everything is drawn and sent; with two numbers, the usual and the
longest of 30 to 60 times. The computer also had other work, so each number is the smallest of three
runs. "One line" is a text without a single line break. Of nothing but empty lines, until all of the file
is there it takes twice as long as with ordinary ones.

After a file has loaded, its lines are still being counted in small portions, which takes up to
three seconds with 100 MB. A letter that is typed meanwhile can wait for one of them. With nothing
but empty lines that usually makes 12 to 19 ms instead of 5 to 9: more than the goal of 16 ms. It
does not grow with the file. While the computer had much other work, single letters took up to
31 ms, in ordinary texts of 10 MB, too.

| X | 1 MB, lines | 10 MB, lines | 100 MB, lines | 100 MB, one line |
|---|---|---|---|---|
| First screen of a file | 5 | 7 | 5 | 5 |
| All of the file is there | 14 | 34 | 181 | 214 |
| To the end (Ctrl+End) | 3 | 2 | 3 | 4 |
| A letter at the end | 2 / 4 | 5 / 9 | 5 / 6 | 4 / 5 |
| A letter at the start | 1 / 2 | 2 / 3 | 4 / 5 | 4 / 5 |
| A letter in the middle | 2 / 3 | 2 / 3 | 5 / 7 | 4 / 6 |
| Scrolling by three rows | 1 / 2 | 2 / 2 | 6 / 7 | 6 / 8 |
| Another width of the window | 8 / 11 | 8 / 10 | 7 / 10 | 8 / 9 |
| Cutting everything | 1 | 1 | 1 | 1 |
| Pasting it again | 6 | 10 | 40 | 69 |
| Memory of the program, MB | 1.7 | 10.7 | 100.9 | 100.9 |

| Wayland (Sway) | 1 MB, lines | 10 MB, lines | 100 MB, lines | 100 MB, one line |
|---|---|---|---|---|
| First screen of a file | 5 | 8 | 4 | 7 |
| All of the file is there | 13 | 43 | 200 | 234 |
| To the end (Ctrl+End) | 3 | 3 | 3 | 4 |
| A letter at the end | 3 / 4 | 5 / 8 | 5 / 8 | 5 / 8 |
| A letter at the start | 2 / 3 | 2 / 3 | 4 / 6 | 4 / 7 |
| A letter in the middle | 2 / 4 | 2 / 4 | 5 / 6 | 5 / 7 |
| Scrolling by three rows | 2 / 2 | 2 / 2 | 6 / 8 | 6 / 7 |
| Cutting everything | 1 | 1 | 1 | 1 |
| Pasting it again | 7 | 12 | 42 | 66 |
| Memory of the program, MB | 1.7 | 10.7 | 100.9 | 100.9 |

The same without breaking long lines, which a program can switch off (`NO_WRAP=1`):

| X, no word wrap | 1 MB, lines | 10 MB, lines | 100 MB, lines | 100 MB, one line |
|---|---|---|---|---|
| First screen of a file | 6 | 5 | 5 | 3 |
| All of the file is there | 16 | 29 | 168 | 82 |
| To the end (Ctrl+End) | 1 | 1 | 2 | 33 |
| A letter at the end | 1 / 1 | 2 / 4 | 3 / 4 | 1 / 1 |
| A letter at the start | 2 / 2 | 2 / 2 | 3 / 4 | 1 / 1 |
| A letter in the middle | 1 / 2 | 2 / 2 | 3 / 5 | 1 / 1 |
| Scrolling by three rows | 1 / 3 | 2 / 2 | 5 / 7 | 1 / 1 |
| Another width of the window | 2 / 3 | 2 / 2 | 5 / 5 | 1 / 2 |
| Cutting everything | 1 | 1 | 1 | 1 |
| Pasting it again | 5 | 8 | 39 | 100 |
| Memory of the program, MB | 1.7 | 10.7 | 100.9 | 100.9 |

| Wayland, no word wrap | 1 MB, lines | 10 MB, lines | 100 MB, lines | 100 MB, one line |
|---|---|---|---|---|
| First screen of a file | 5 | 5 | 5 | 2 |
| All of the file is there | 13 | 34 | 181 | 90 |
| To the end (Ctrl+End) | 1 | 1 | 2 | 33 |
| A letter at the end | 1 / 2 | 3 / 4 | 3 / 4 | 1 / 2 |
| A letter at the start | 2 / 3 | 2 / 2 | 4 / 5 | 1 / 1 |
| A letter in the middle | 2 / 3 | 2 / 2 | 4 / 6 | 1 / 2 |
| Scrolling by three rows | 2 / 2 | 2 / 2 | 6 / 7 | 1 / 1 |
| Cutting everything | 1 | 1 | 1 | 1 |
| Pasting it again | 5 | 8 | 40 | 100 |
| Memory of the program, MB | 1.7 | 10.7 | 100.9 | 100.9 |

Under Wayland, Sway changed the width of the window 60 times: at most 6 ms each, with 100 MB, too.

After the width has changed, the rows of 100 MB are counted again in the background, for about a
second. The window can be used meanwhile, only the size of the box in the scroll bar is a guess.

1 GB works in the same way (one run, X): the first screen after 11 ms, all of it after 1.6 s, a
letter takes 8 to 9 ms, usually, and the memory is 1,002 MB. Counting its rows takes 8 s. If all of
it is one line: 22 ms, 2.3 s, 10 to 12 ms, and pasting it takes 0.4 s.

The own memory of the Calculator, which has no text area, is as before: 348 KB.

One line of 1 and 10 MB, measured on 2026-12-31 in the same way:

| One line | X, 1 MB | X, 10 MB | Wayland, 1 MB | Wayland, 10 MB |
|---|---|---|---|---|
| First screen of a file | 9 | 11 | 6 | 9 |
| All of the file is there | 27 | 61 | 17 | 62 |
| To the end (Ctrl+End) | 6 | 6 | 4 | 7 |
| A letter at the end | 5 / 9 | 9 / 10 | 3 / 5 | 9 / 12 |
| A letter at the start | 4 / 6 | 4 / 6 | 4 / 6 | 5 / 7 |
| A letter in the middle | 5 / 7 | 6 / 6 | 5 / 7 | 7 / 9 |
| Scrolling by three rows | 3 / 7 | 3 / 7 | 5 / 6 | 5 / 8 |
| Another width of the window | 12 / 15 | 9 / 14 | | |
| Cutting everything | 1 | 1 | 2 | 2 |
| Pasting it again | 11 | 20 | 12 | 20 |
| Memory of the program, MB | 1.8 | 10.8 | 1.7 | 10.7 |

| One line, no word wrap | X, 1 MB | X, 10 MB | Wayland, 1 MB | Wayland, 10 MB |
|---|---|---|---|---|
| First screen of a file | 3 | 5 | 4 | 4 |
| All of the file is there | 4 | 14 | 4 | 15 |
| To the end (Ctrl+End) | 2 | 6 | 3 | 6 |
| A letter at the end | 2 / 3 | 2 / 3 | 3 / 3 | 3 / 4 |
| A letter at the start | 1 / 2 | 1 / 2 | 2 / 2 | 2 / 2 |
| A letter in the middle | 2 / 4 | 2 / 4 | 3 / 3 | 3 / 3 |
| Another width of the window | 2 / 3 | 2 / 4 | | |
| Cutting everything | 1 | 1 | 1 | 1 |
| Pasting it again | 3 | 17 | 4 | 16 |
| Memory of the program, MB | 1.8 | 10.8 | 1.7 | 10.7 |

## M9, 2026-12-31

`tools/measure.sh 60`: X only, type Release, Xvfb, two running. The computer also had other work.

| | Goal | Calculator | Parts Sampler |
|---|---|---|---|
| Own memory | under 2 MB, under 3 MB | 344 KB | 1,100 KB |
| Shared code | | 3,368 KB | 3,380 KB |
| Start to visible window (middle of 11) | under 100 ms | 8.4 ms, at most 11.1 ms | 27.6 ms, at most 29.3 ms |
| Wake-ups in 60 seconds idle | 0 | 0 | 0 |

The Calculator needs no library that it did not need before: only the C library and libX11 with
what that one brings.

The Calculator with the library from before M9 (tag `m8`) and with this one, X only, type Release,
measured six times in turns: start 7.0 and 7.4 ms, which is less than the difference between two
rounds, and own memory 328 and 336 KB. Those 8 KB are single pages: one for the longer lists of
addresses in the larger library, the others are heap and stack.

`libtwotone.so`, stripped, without its 138 KB of font data. M9 has added large texts, the Font
window and printing, and its goal was still the one of M6, 250 KB:

| Build type | X | X, no printing | X and Wayland | X and Wayland, no printing |
|---|---|---|---|---|
| MinSizeRel | 372 KB | 278 KB | 414 KB | 315 KB |
| RelWithDebInfo (`-O2`) | 475 KB | 356 KB | 524 KB | 401 KB |
| Release (`-O3`) | 565 KB | 421 KB | 619 KB | 475 KB |

All of them are over that goal. 35,109 lines without font data and tests.

## A new goal for the size, 2027-01-01

The goal is now the whole file, with its font data, with everything switched on, for X and Wayland,
stripped and built to be small (MinSizeRel): under 600 KiB, which is 614,400 bytes. It may grow past
that when more features come.

| `libtwotone.so` | Bytes | KiB |
|---|---|---|
| At the end of M9 | 551,768 | 539 |
| With fullscreen, hidden items, and items on a picture | 559,992 | 547 |
| With the pointer and the wheel on a picture | 559,992 | 547 |
| With symbols on buttons | 564,088 | 551 |
| With copying of texts and pictures | 568,184 | 555 |
