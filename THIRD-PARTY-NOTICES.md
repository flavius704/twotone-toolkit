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

## Wayland protocol descriptions

Five descriptions of protocols, in XML. `wayland-scanner` turns them into C code
while building. All five have the same licence (MIT), printed below.

**In our binaries, when `TWOTONE_WAYLAND` is on.** The XML files are not in this
repository; they come from the `wayland-protocols` package of the system,
https://gitlab.freedesktop.org/wayland/wayland-protocols

- `xdg-shell.xml`: windows and menus.

  > Copyright © 2008-2013 Kristian Høgsberg  
  > Copyright © 2013      Rafael Antognolli  
  > Copyright © 2013      Jasper St. Pierre  
  > Copyright © 2010-2013 Intel Corporation  
  > Copyright © 2015-2017 Samsung Electronics Co., Ltd  
  > Copyright © 2015-2017 Red Hat Inc.

- `xdg-decoration-unstable-v1.xml`: who draws the title bar.

  > Copyright © 2018 Simon Ser

- `xdg-activation-v1.xml`: lets a window come to the front.

  > Copyright © 2020 Aleix Pol Gonzalez <aleixpol@kde.org>  
  > Copyright © 2020 Carlos Garnacho <carlosg@gnome.org>

- `primary-selection-unstable-v1.xml`: what the middle button puts in.

  > Copyright © 2015, 2016 Red Hat

**In the repository, for tests only.** Not in the library.

- `tests/protocols/virtual-keyboard-unstable-v1.xml`, unchanged, from wlroots,
  https://gitlab.freedesktop.org/wlroots/wlroots

  > Copyright © 2008-2011  Kristian Høgsberg  
  > Copyright © 2010-2013  Intel Corporation  
  > Copyright © 2012-2013  Collabora, Ltd.  
  > Copyright © 2018       Purism SPC

- `tests/protocols/wlr-virtual-pointer-unstable-v1.xml`, unchanged, from
  https://gitlab.freedesktop.org/wlroots/wlr-protocols

  > Copyright © 2019 Josef Gajdusek

The licence of all five:

> Permission is hereby granted, free of charge, to any person obtaining a
> copy of this software and associated documentation files (the "Software"),
> to deal in the Software without restriction, including without limitation
> the rights to use, copy, modify, merge, publish, distribute, sublicense,
> and/or sell copies of the Software, and to permit persons to whom the
> Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice (including the next
> paragraph) shall be included in all copies or substantial portions of the
> Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
> THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
> FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
> DEALINGS IN THE SOFTWARE.
>

## Pictures of the screen

`docs/pictures/` has two pictures of our programs in use. Around them, the work of others can be
seen: the window managers twm (on FreeBSD) and IceWM (on the Hurd), xterm, and xclock. Nothing
of it is used in the toolkit.

# Used but not included

We only use these. No part of them is in this repository or in a normal
build of the library.

| Library | When |
|---|---|
| libX11 | `TWOTONE_X` |
| libwayland-client, xkbcommon | `TWOTONE_WAYLAND` |
| FreeType, fontconfig | `TWOTONE_TRUETYPE`; loaded when a program uses a system font |
| libcups | `TWOTONE_CUPS`; only the program `twotone-print` is linked with it, not the library |
