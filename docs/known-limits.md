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
- **Fonts without Latin letters are not offered** in the font window, because the sample could not
  be read in them. A program can still use such a font by its name.
- **On paper, all letters are drawn one after the other**, as in a window: from left to right, not
  joined, and without the finer distances between certain pairs. A letter that the chosen font does
  not have is a box.
- **A PDF file is not compressed**, because that would need another library. A page of text takes
  little more than the text itself, but a photo takes 3 bytes for each pixel.
- **A line of more than 32 KB in a text area** can have a row that ends early, about every 64 KB.
  That is only on the screen: the text itself stays as it is.
- **A menu that is higher than the screen** does not scroll. With 800 pixels, that is about 19
  entries.
- **A number that is out of range** stays, with a sign, until the user goes elsewhere. Then the old
  number comes back, and the program is not told.
- **At most 8 programs at the same moment can take a large copied text or picture.** The others
  get nothing, and have to ask again. A text of some KB has no such limit.
- **Some places have no trash.** A file is only moved to a trash on its own disk, and never copied
  to another one. If the user may not write to the top folder of that disk, it stays where it is,
  and the program hears why. A part of a btrfs disk, a subvolume, counts as a disk of its own: file
  managers may not look into the trash there, but `tt_take_back()` finds what is in it. And where
  one disk is mounted in two places (a bind mount), a file in the second one cannot go to the trash
  of the first.
- **Bringing back on FAT disks.** `tt_take_back()` never replaces a file. But FAT knows no second
  names for a file, so there, and for files of other users, it has to look first and move then. If
  another program makes a file with the same name in the moment between, that one is lost.
- **No emergency stop.** A stop button is an ordinary button that is found quickly.

## In what TT/AT stands on

These are not our faults, but a program that uses TT/AT can meet them.

- **Sway: a tool window does not stay in front.** Sway puts the window that was clicked last over
  all others, also over a window of `tt_tool_window()` that belongs to it.
- **The Hurd: a watched file that was closed.** If a program closes a descriptor without
  calling `tt_unwatch()` first, `poll()` in glibc does not report it, and without a time limit
  it never returns: the program hears nothing any more. Repaired on 27 December 2026 in
  [hurdkit/glibc, pull request 22](https://github.com/hurdkit/glibc/pull/22), so it depends on
  the glibc of the system. Our test `test_closed` expects the fault there until then.
- **The Hurd: signals wipe vector registers.** Since September 2025, `sigreturn()` in glibc clears
  a piece of the stack that it is about to use, and the end of the saved registers lies there.
  After every signal that a program handles on its normal stack, all SSE registers are 0 without
  AVX, and with AVX the upper halves of most of them. Our library sets no signal handler, but in a
  program that has one, anything can come out wrong, our drawing too. Xvfb, the X server without a
  screen, has a timer that sends it signals all the time: it crashes there within minutes, or a few
  pixels are black. So some of our tests with a window manager fail there by chance. With
  `Xvfb -dumbSched`, without a timer, all of them passed. (glibc 2.44, 64 bits; with AVX only on an
  emulated processor.) Reported on
  [bug-hurd](https://lists.gnu.org/archive/html/bug-hurd/2026-12/msg00472.html), and repaired on
  30 December 2026 in [glibc, commit f63444c8][glibc-f63444c8]. With this repair, all of our tests
  passed with the normal Xvfb. A system whose glibc does not have it yet, such as 2.44, still needs
  `-dumbSched`.
- **The Hurd: a limit of addresses breaks the heap.** If the heap shrinks while `RLIMIT_AS` is lower
  than what the program uses, a part of it is missing later, and the next `malloc()` that needs
  this part crashes, also without the limit. A program of 20 lines without our library shows it
  (glibc 2.44, 64 bits). Only our test of little memory sets such a limit. It tries it in a
  process of its own first, and is left out there.
- **FreeBSD 14.0 to 14.2 on 32-bit ARM: signals change vector registers.** If a signal handler uses
  them, the program that was interrupted goes on with the values of the handler. Our library sets no
  signal handler, but Xvfb has a timer that sends it signals all the time, and on a Raspberry Pi 2
  it crashed now and then. `Xvfb -dumbSched` has no timer. Repaired after 14.2, in
  [commit d94ff663b6a6](https://reviews.freebsd.org/rGd94ff663b6a6e208af2bc27474e00d96659fcb41).
- **X: a lost server.** A program can connect again as often as it likes. No open file stays
  behind. But if a text field had the keyboard, Xlib's input method keeps about 400 KB each
  time (35 KB in the language "C"): closing it would need an answer from the server that is
  gone.
- **Saving a PDF over another file that has an access control list.** The new file gets the group and
  the ordinary rights of the old one, but not its list. A list can also change what the ordinary
  rights mean, and a folder can have one for all new files in it. So where lists are used, look at
  who can read the file after saving.
- **A program that ends while a disk does not answer.** An unfinished PDF is removed. If the disk
  takes longer than about a second only to make the empty file, or to give the finished one its
  name, that one can stay, with a name like `print.part0`.
- **Printing: what is set for a whole CUPS server under the names of a PPD file,** such as
  `PageSize-default=Letter` or `Duplex-default=None`, wins against what the user chooses in the
  print window. The usual `lpadmin -p NAME -o PageSize=A4` and everything that `lpoptions` has set
  for a user do no harm.
- **Printing: "At 22:30" on the day when summer time ends.** CUPS knows only times of day, so it
  takes the next 22:30 after now. If that is more than 24 hours away, which is possible only on this
  one day, it prints a day too early.
- **Printing: on the BSDs it can take some seconds until a printer is known.** The window says
  "Asking the printer..." for that long, 6 seconds in our test on OpenBSD. CUPS has names for the
  options of a printer, and when it is asked through its socket, as usual, it says that they are at
  `http://localhost/`, without its port. So its library tries port 80 in vain, again for each name.
  Such names that only the printer knows are missing then, on all systems. With
  `CUPS_SERVER=localhost:631`, if CUPS listens there, neither happens.
- **Printing: a few options of a printer are not in its table:** those that want a text, and
  numbers with 1000 values or more. They stay as the printer has them.
- **X: an input method that hangs, or ends in the middle of a question.** Xlib waits for its
  answer without a limit, and the program with it, like every program that uses Xlib for
  this. If the X server is lost meanwhile, the wait ends.
- **twm: no window fills the whole screen.** It does not know that wish, and
  `tt_set_fullscreen()` returns `TT_ERROR_NOT_SUPPORTED`. The same goes for an X server without a
  window manager.
- **IceWM: a key right after a click.** IceWM holds a click back for a moment to look at it, but not
  the keys. A key within about a millisecond after a click can arrive before it. That matters only
  to programs that play the user, such as our tests.
- **Sway 1.11, a large text from a program that uses X.** When a program on Wayland takes a copied
  text of more than some MB from it, only the beginning arrives, or nothing. The same happens to
  other programs, for instance xclip. From Wayland to X, all of it arrives, and between two programs
  on an X server, too.
- **X: an open menu holds the mouse,** so that a click beside it closes it. If the program
  hangs at that moment, no other program gets clicks until it is ended. The keyboard is
  never taken.
- **Sway 1.11 under Wayland: a window without the keyboard.** If another window becomes the active
  one while a menu is open, by a command or a key of Sway, Sway can take the keyboard away and
  not give it back, although it shows the window as active. Clicking into it hardly ever helps
  (once in 34 cases), going to another window and back does. A program cannot ask for the
  keyboard. We have seen the same once with a single window, when one menu followed another at
  once. In KWin 6.6 the same test never lost it.
- **Sway 1.11 under Wayland: a window that jumps between two sizes.** If the size of a window
  changes several times quickly and the program answers later than Sway waits, Sway can ask for the
  last two sizes by turns until the size changes again. KCalc has it as well. The program goes on
  meanwhile, but uses the processor to draw both.
- **Sway 1.11 and 1.12, programs that use X:** now and then, above all when the computer is busy,
  Sway does not show a window or a menu that is there, whichever program opened it. Escape closes
  such a menu. Two faults of wlroots, both repaired since, but not in every
  release: [Sway issue 9316](https://github.com/swaywm/sway/issues/9316), repaired in
  [commit 08a9f9f1](https://gitlab.freedesktop.org/wlroots/wlroots/-/commit/08a9f9f14fc8fd173d1768588699d2e152b6cde6),
  which we met on OpenBSD; and while Sway is starting,
  [merge request 5520](https://gitlab.freedesktop.org/wlroots/wlroots/-/merge_requests/5520),
  which is not in 0.20.3. Under Wayland itself it does not happen.
- **Sway 1.11, programs that use X: a click without effect.** If a menu closes when the button goes
  down, the X server sometimes does not hear that the button came up again. It takes the button for
  held, and the next click can get lost. Each time we saw it, the one after that worked. In our test
  one of about 10,900 clicks was lost in this way. After a program that uses only Xlib the server
  can also take the button for held.

[glibc-f63444c8]: https://sourceware.org/git/?p=glibc.git;a=commit;h=f63444c892a5442717fe623601ca5eee5125dec0
