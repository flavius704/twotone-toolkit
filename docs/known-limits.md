# Known limits

Faults and limits that we know of, as of December 2026.

## In TT/AT itself

- **What needs a certain device.** Text can only be written with a keyboard, or with one that the
  desktop shows on the screen. Several rows of a list are chosen with Ctrl or Shift. The context
  menu of something that never has the keyboard, such as a picture or a label, opens only with
  the mouse or a finger. And without a keyboard, text can be copied only by selecting it and
  pressing the middle button.
- **A real touch screen was never used.** Fingers are handled like the left button, and that code
  under Wayland is not part of our tests.
- **Letters.** The built-in font has Latin, Greek and Cyrillic letters. Others are shown as boxes,
  except on buttons, which can use a font of the system. Text is always drawn from left to right,
  and letters are not joined.
- **A menu that is higher than the screen** does not scroll. With 800 pixels, that is about 19
  entries.
- **A number that is out of range** stays, with a sign, until the user goes elsewhere. Then the old
  number comes back, and the program is not told.
- **No emergency stop.** A stop button is an ordinary button that is found quickly.

## In what TT/AT stands on

These are not our faults, but a program that uses TT/AT can meet them.

- **The Hurd: a watched file that was closed.** If a program closes a descriptor without
  calling `tt_unwatch()` first, `poll()` in glibc does not report it, and without a time limit
  it never returns: the program hears nothing any more. Repaired on 27 December 2026 in
  [hurdkit/glibc, pull request 22](https://github.com/hurdkit/glibc/pull/22), so it depends on
  the glibc of the system. Our test `test_closed` expects the fault there until then.
- **The Hurd: a signal can clear registers.** After a signal, the SSE registers of the interrupted
  program sometimes hold 0. A program of 40 lines without our toolkit shows it: it fills memory
  while a timer interrupts it, and a part of the memory gets 0 instead of the value. Xvfb, the X
  server without a screen, has such a timer. Probably that is why it crashes there within minutes,
  or a few pixels of a row are black, and why some of our tests with a window manager fail there
  by chance. With `Xvfb -dumbSched`, without a timer, a whole run of them passed. With glibc 2.44
  and gnumach 1.8 of February 2026, 64 bits; a newer gnumach was not tried. One fault of this kind
  was [repaired in glibc](https://www.mail-archive.com/bug-hurd@gnu.org/msg38116.html) in February
  2026.
- **X: a lost server.** A program can connect again as often as it likes. No open file stays
  behind. But if a text field had the keyboard, Xlib's input method keeps about 400 KB each
  time (35 KB in the language "C"): closing it would need an answer from the server that is
  gone.
- **X: an input method that hangs, or ends in the middle of a question.** Xlib waits for its
  answer without a limit, and the program with it, like every program that uses Xlib for
  this. If the X server is lost meanwhile, the wait ends.
- **IceWM: a key right after a click.** IceWM holds a click back for a moment to look at it, but not
  the keys. A key within about a millisecond after a click can arrive before it. That matters only
  to programs that play the user, such as our tests.
- **X: an open menu holds the mouse,** so that a click beside it closes it. If the program
  hangs at that moment, no other program gets clicks until it is ended. The keyboard is
  never taken.
- **Sway 1.11 under Wayland: a window without the keyboard.** If another window becomes the active
  one while a menu is open, by a command or a key of Sway, Sway can take the keyboard away and
  not give it back, although it shows the window as active. Clicking into it hardly ever helps
  (once in 34 cases), going to another window and back does. A program cannot ask for the
  keyboard. We have seen the same once with a single window, when one menu followed another at
  once. In KWin 6.6 the same test never lost it.
- **Sway 1.11 and 1.12, programs that use X:** now and then, above all when the computer is busy,
  Sway does not show a window or a menu that is there, whichever program opened it. Escape closes
  such a menu. Two faults of wlroots, both repaired since, but not in every
  release: [Sway issue 9316](https://github.com/swaywm/sway/issues/9316), repaired in
  [commit 08a9f9f1](https://gitlab.freedesktop.org/wlroots/wlroots/-/commit/08a9f9f14fc8fd173d1768588699d2e152b6cde6),
  which we met on OpenBSD; and while Sway is starting,
  [merge request 5520](https://gitlab.freedesktop.org/wlroots/wlroots/-/merge_requests/5520),
  which is not in 0.20.3. Under Wayland itself it does not happen.
