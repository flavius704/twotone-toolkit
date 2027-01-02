# Using TT/AT inside another event loop

A program can let `tt_wait()` do the waiting. A program that already has an
event loop, such as Qt Core, GLib or Python's asyncio, waits by itself instead:

1. Ask `tt_descriptors()` which file descriptors to wait on. Wait until one of
   them can be **read**. No other condition is needed, and no time limit: TT/AT
   has no timers.
2. When one of them can be read, call `tt_wait(&event, 0)` again and again and
   handle each event, **until it returns 0**. A negative number is an error. If
   it is `TT_ERROR_SERVER_LOST`, stop watching the descriptors at once: that one
   can always be read from now on, and your loop would run without a pause.
3. Only then go back to sleep.

```c
int descriptors[8];
struct pollfd waiting[8];
tt_event event;
int result;

for (;;) {
    while ((result = tt_wait(&event, 0)) > 0)
        handle(&event);
    if (result < 0)
        break;
    /* Without tt_watch() and tt_offer_picture() there are 2, and one more after
     * tt_hand_over(). The result is how many there are, also if that is more than
     * there is room for: 5 of your own fit here. */
    int count = tt_descriptors(descriptors, 8);
    for (int i = 0; i < count; i++) {
        waiting[i].fd = descriptors[i];
        waiting[i].events = POLLIN;
    }
    poll(waiting, count, -1);
}
```

`tests/test_loop.c` is a complete program of this kind.

## The rule before sleeping

**The last call to TT/AT before going to sleep must be a `tt_wait()` with a
timeout of 0 that returned 0.**

This also holds when the loop was woken by something else, such as a timer of
the program. If the program called any other `tt_` function since then, for
example `tt_set_text()`, it has to call `tt_wait(&event, 0)` until it returns 0
before it sleeps. In Qt or GLib, do this at the end of every handler that calls
TT/AT, or in the hook that runs before the loop sleeps.

If a program breaks this rule, nothing crashes, but windows can stand still
until the next key or click. The reasons differ a little:

**On X**

- *Drawing and requests are held back.* `tt_set_text()` and the others only note
  what changed. `tt_wait()` draws it and sends it to the server.
- *Events can already be in memory.* When the X library talks to the server, it
  may read events from the connection on the way and keep them in its own queue.
  The descriptor then has nothing to read, although events are waiting. Only
  `tt_wait()` empties that queue.

**On Wayland**

- *Drawing and requests are held back*, in the same way.
- *Events can already be in memory* here as well, read but not handled yet.
- *The server waits for answers.* It asks whether a program is alive and how
  large a window will be. The answers are sent by `tt_wait()`. A program that
  does not answer is shown as "not responding".

When `tt_wait()` has returned 0, all this is done on both systems: everything is
drawn, everything is sent, and nothing is left in memory. If something is left
to do nevertheless, `tt_wait()` has seen to it that the descriptor of `tt_wake()`
can be read: while a file is read, under X while a large text or picture goes to another program
or comes from one, and when the server asks for another size
again and again, which Sway can do. So the program may always wait with `poll`,
`epoll`, `kqueue` or anything else, for level or for edge.

There is one exception, on Wayland only: while a copied text or picture of more than about 64 KB
goes to another program, and all our windows are hidden, nothing wakes the loop.
`tt_wait()` with a time limit looks after it by itself. In another loop, the rest
goes on when a window is seen again or anything else happens. The same is true
for a key that is held after there was no memory for a picture in a new size: it repeats
again when the window could be drawn.

Also on Wayland only: while a text or picture is on its way that is too large to go at once, each
`tt_wait()` may work on it for about 10 milliseconds, even with a timeout of 0. In another
loop it goes on with every picture, so what is large takes a little longer there.

On X only: a program that wants something large and then takes nothing is given up after ten seconds.
`tt_wait()` with a time limit does that by itself. In another loop it happens when anything else
does. Until then, a helper that writes a picture for `tt_offer_picture()` waits.

If the server is slow to take what is sent, `tt_wait()` waits until it does,
even with a timeout of 0. The program never has to wait for "can be written".

## Which descriptors

- The connection to the X or Wayland server.
- One that `tt_wake()` uses. So `tt_wake()` works from another thread here too. While a
  file chooser is open, it also becomes readable when more of a folder has been read; while a
  font chooser is open, when the fonts of the system are known; while a print window is
  open, when a printer has answered or a file has been saved; and while a text area reads a file
  or counts the lines of a large text, until that is finished. The same happens when there was
  no time to draw everything, and under X while a large text is on its way, see above.
- After `tt_hand_over()`, in the first copy of a program: the one where later starts knock.
- Those given to `tt_watch()`. A program with its own loop does not need
  `tt_watch()`; it can wait on its descriptors directly. If it uses it, it must
  read the data when `TT_EVENT_DESCRIPTOR` arrives. Otherwise the event comes
  again and `tt_wait()` never returns 0.

- Under X, after `tt_offer_picture()`: one for each program that is just getting the
  picture, and only while the library waits for its next part.

The list changes only when the program calls `tt_watch()`, `tt_unwatch()`,
`tt_hand_over()`, `tt_quit()` or `tt_init()`. **After `tt_offer_picture()` it also changes
by itself**, in `tt_wait()`. So ask `tt_descriptors()` each time before sleeping, as in the
example, and leave room for 8 more. Never read from, write to or close these
descriptors.
