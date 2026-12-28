# Third-party notices

Everything in this repository or in our binaries that somebody else made.

## Terminus Font 4.49.1

- Home: https://terminus-font.sourceforge.net/
- Use: the default font of TT/AT. We use the sizes 8x16 normal, 8x16 bold and
  16x32 bold.
- In the repository: `ter-u16n.bdf`, `ter-u16b.bdf`, `ter-u32b.bdf`, `AUTHORS`
  and `OFL.TXT` in `third_party/terminus-font/`, unchanged from the release
  archive `terminus-font-4.49.1.tar.gz`. The scripts of that archive are under
  another licence (GPL) and are not included or used.
- `ll2.diff` in the same directory is the font's own variant of the small l,
  cut down to these three files. The conversion applies it.
- In our binaries: `tools/convert-font.py`, which is our own, converts these
  files to a table in C. The table is a modified version in the sense of the
  licence. It is named "TwoTone Screen" and stays under the SIL Open Font
  License, not under our MIT licence.
- Copyright, copied from `OFL.TXT`:

  > Copyright (C) 2020 Dimitar Toshkov Zhekov,
  > with Reserved Font Name "Terminus Font".

- Licence: SIL Open Font License 1.1, full text in
  [third_party/terminus-font/OFL.TXT](third_party/terminus-font/OFL.TXT).

# Used but not included

We only link to these. No part of them is in this repository or in a normal
build of the library.

| Library | When |
|---|---|
| libX11 | `TWOTONE_X` |
| libwayland-client, xkbcommon | `TWOTONE_WAYLAND` |
| FreeType, fontconfig | `TWOTONE_TRUETYPE`, from milestone M5 |
