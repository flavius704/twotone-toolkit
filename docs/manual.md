# The manual of the TwoTone Application Toolkit

This is for people who write a program with TwoTone. It is written in C, and [chapter
15](#15-other-languages) says how to do the same in other languages. `twotone.h` has a few more
details of each function. Whole programs are in [`examples/`](../examples): the same shopping list
in C, C++, Python and Rust.

1. [The first window](#1-the-first-window)
2. [Compiling](#2-compiling)
3. [How a program works](#3-how-a-program-works)
4. [Windows and dialogs](#4-windows-and-dialogs)
5. [Where things stand](#5-where-things-stand)
6. [Parts to press and choose](#6-parts-to-press-and-choose)
7. [Text](#7-text)
8. [Lists, tables and logs](#8-lists-tables-and-logs)
9. [Menus, keys and help](#9-menus-keys-and-help)
10. [Asking the user](#10-asking-the-user)
11. [Pictures, colours, fonts and icons](#11-pictures-colours-fonts-and-icons)
12. [Printing and drawing](#12-printing-and-drawing)
13. [Waiting, threads and other event loops](#13-waiting-threads-and-other-event-loops)
14. [Programs that move something](#14-programs-that-move-something)
15. [Other languages](#15-other-languages)
16. [Errors](#16-errors)
17. [Limits](#17-limits)
18. [Trying a program](#18-trying-a-program)

## 1. The first window

```c
#include <twotone.h>

int main(void)
{
    tt_event event;
    int window, button;

    if (tt_init(TT_API_1) < 0)
        return 1;
    window = tt_window("Hello", TT_COLOURS_2);
    tt_label(window, "This is a window.");
    button = tt_button(window, "Close");
    tt_show(window);
    while (tt_wait(&event, -1) > 0)
        if (event.type == TT_EVENT_CLOSE ||
            (event.type == TT_EVENT_PRESS && event.item == button))
            break;
    tt_quit();
    return 0;
}
```

The program makes a window, puts two things in it, shows it, and waits until the user does
something. The window has the right size by itself. It can be used with a pointer, with the
keyboard and with a finger. There is nothing more to do for that.

## 2. Compiling

    cc hello.c -o hello $(pkg-config --cflags --libs twotone)

If the library is installed in a place of your own, such as `~/.local`, two programs have to
know that: `pkg-config` when you compile, and the system when your program starts.

    export PKG_CONFIG_PATH=$HOME/.local/lib64/pkgconfig
    export LD_LIBRARY_PATH=$HOME/.local/lib64

(On some systems the folder is `lib` and not `lib64`, or has the name of the machine below it.)
With `pkg-config --static` and the file `libtwotone.a`, the library becomes a part of your
program.

## 3. How a program works

```c
int tt_init(int api_version);
void tt_quit(void);
int tt_wait(tt_event *event, int timeout_ms);
const char *tt_error_text(int error);
```

**Everything is a number.** Windows and items are numbers greater than 0, called handles. You
get one when you make something, and give it to other functions. After the thing is gone, its
number means nothing any more, and is not used again for something else.

**Every error is a negative number**, for all functions with a result. `tt_error_text()` says
what it means. A wrong handle is never dangerous: the function returns `TT_ERROR_HANDLE` and does
nothing. So a program can make a whole window without looking at each result: if one part could
not be made, everything that is put into it fails as well. Look at the results at least while you
develop.

**Texts** are UTF-8 and end with a 0, as usual in C. The library copies every text and every
picture that you give it. You can free or change yours at once.

**The program goes round in a loop.** `tt_wait()` draws what has changed, and waits until
something happens. Nothing is seen before it is called. It returns

- 1 when there is an event,
- 0 when the time is over: `timeout_ms` is in thousandths of a second. -1 waits for ever, 0 does
  not wait at all,
- a negative number if something is wrong. Then stop: the display server may be gone.

While your program calculates, its window stands still. For work that takes longer, see
[chapter 13](#13-waiting-threads-and-other-event-loops).

What happened stands in a `tt_event`. `event.type` says which of the other fields mean something:

| `event.type` | What happened | Fields |
|---|---|---|
| `TT_EVENT_PRESS` | a button or an entry of a menu was pressed | `item` |
| `TT_EVENT_CHANGE` | the user changed a value or a text. Read it with `tt_value()` or `tt_text()`. Of `tt_pages()`, `event.value` is the page | `item`, `value` |
| `TT_EVENT_ACTIVATE` | Enter in a field or a number, or Enter or two clicks on a row. Not if a button has Enter as its key: then only that is pressed | `item` |
| `TT_EVENT_CLOSE` | the user wants to close a window. It stays until you call `tt_close()` | `window` |
| `TT_EVENT_KEY` | a key that nothing in the window uses | `window`, `key`, `modifiers` |
| `TT_EVENT_ANSWER` | the user answered a question | `item`, `value`, `window` |
| `TT_EVENT_LOADED` | `tt_read_text()` has read the file, or failed | `item`, `value`, `window` |
| `TT_EVENT_CURSOR` | in a text area, something that `tt_text_state()` tells has changed | `item` |
| `TT_EVENT_TAB_CLOSE`, `TT_EVENT_TAB_NEW` | the cross on a tab, or the + behind them, was pressed | `item` |
| `TT_EVENT_HANDED` | the program was started again, and that start has given its files to this one | `item`, `value` |
| `TT_EVENT_SORT` | the heading of a table was pressed. Unless you sort it yourself, there is nothing to do | `item` |
| `TT_EVENT_SIZE` | the place for a picture has another size | `item` |
| `TT_EVENT_FULLSCREEN` | a window fills the whole screen now, or no longer: `event.value` is 1 or 0 | `window`, `value` |
| `TT_EVENT_POINTER`, `TT_EVENT_WHEEL` | the pointer or the wheel on a picture, see `tt_set_pointer()` | `item`, `value`, `x`, `y`, `modifiers` |
| `TT_EVENT_WANTED` | another program wants the picture of `tt_offer_picture()`: write it to `event.fd` | `fd` |
| `TT_EVENT_OFFER_OVER` | something else was copied after `tt_offer_picture()`, here or in another program | |
| `TT_EVENT_WAKE` | `tt_wake()` was called | |
| `TT_EVENT_DESCRIPTOR` | a file that you watch has data | `fd` |

`event.age` says how many milliseconds ago the user did it, or -1 if that is not known; see
[chapter 14](#14-programs-that-move-something). `event.item` always is the handle that you got
when you made the item. What your program does itself, for instance with `tt_set_value()`, is
not reported.

**Only one thread** may call the library, the one that called `tt_init()`. The only exception
is `tt_wake()`.

## 4. Windows and dialogs

```c
int tt_set_application(const char *id);
int tt_window(const char *title, int colours);
int tt_dialog(int window, const char *title);
int tt_tool_window(int window, const char *title);
int tt_show(int window);
int tt_present(int window);
int tt_set_fullscreen(int window, int on);
int tt_fullscreen(int window);
int tt_close(int window);
```

Every program should call `tt_set_application()` once, after `tt_init()` and before its first
`tt_show()`. The name is
one of your choice, such as `"garden-planner"`: letters, digits, `-`, `_` and `.`. The desktop
looks for the file `garden-planner.desktop` to find the name and the icon of the program.

For `colours` take `TT_COLOURS_2`. Only a window that shows pictures in colour, or has a part in
a colour of its own, needs `TT_COLOURS_FULL`; everything else looks the same in both. On a display
with too few colours, `tt_window()` then returns `TT_ERROR_COLOURS`. So try again with two:

```c
int panel = tt_window("Oven", TT_COLOURS_FULL);

if (panel == TT_ERROR_COLOURS)
    panel = tt_window("Oven", TT_COLOURS_2);
```

`TT_COLOURS_16` and `TT_COLOURS_256` are not built yet.

A new window cannot be seen. Fill it first, then call `tt_show()`. You can add and change things
later, too. `tt_close()` closes a window and forgets all that was in it. `tt_quit()` closes all.

A dialog belongs to a window and stays in front of it. As long as it is open, the user cannot
use the other window, but your program goes on in its loop. Escape and the close box both send
`TT_EVENT_CLOSE`, with the dialog as `event.window`. To let Enter press a button, give it that
key. This one asks for a name, and does not accept an empty one:

```c
int dialog = tt_dialog(window, "New plant");
int name = tt_field(dialog, "");
int buttons = tt_grid(dialog, 2);
int cancel = tt_button(buttons, "Cancel");
int add = tt_button(buttons, "Add");
char text[200];

tt_set_key(add, TT_KEY_ENTER, 0);
tt_set_focus(name);
tt_show(dialog);
while (tt_wait(&event, -1) > 0) {
    if ((event.type == TT_EVENT_PRESS && event.item == cancel) ||
        (event.type == TT_EVENT_CLOSE && event.window == dialog))
        break;
    if (event.type == TT_EVENT_CHANGE && event.item == name)
        tt_set_valid(name, 1); /* the user is repairing it */
    if (event.type == TT_EVENT_PRESS && event.item == add) {
        if (tt_text(name, text, sizeof text) > 0) {
            printf("a new plant: %s\n", text);
            break;
        }
        tt_set_valid(name, 0);
        tt_set_focus(name);
    }
}
tt_close(dialog);
```

If the user went to "Cancel" with Tab, Enter presses that one, as the frame around it says.

Such a second loop is the shortest way. But the first loop does not run meanwhile, so everything
that has to go on must be done here as well. In a larger program, keep one loop for all windows.

For a message or a simple question you need no dialog of your own: see
[chapter 10](#10-asking-the-user).

**A tool window**, made with `tt_tool_window()`, stays in front of its window as well, but does
not stop it: the user can go to and fro between both. That is right for searching, or for a
palette. It belongs to the same loop, and `event.window` says where something happened. A dialog
of the main window stops the tool window, too.

`tt_present()` brings a window to the front. The desktop may refuse, so that nobody is disturbed
while typing somewhere else.

`tt_set_fullscreen(window, 1)` lets a window fill the whole screen, without a title bar, and 0 gives
the screen back. You can call it before `tt_show()`, too. It is only for windows made with
`tt_window()`. The desktop does it, and the user can do it with the keys of the desktop: in both
cases `TT_EVENT_FULLSCREEN` says so, and that is the moment to change what is in the window.
`tt_fullscreen()` tells how it is now. Where the desktop cannot do it, such as twm,
`tt_set_fullscreen()` returns `TT_ERROR_NOT_SUPPORTED`.

For showing one picture, hide everything else with `tt_set_shown()`. If the place for the picture is
all that is left, it has no frame and no margin. Where the picture ends, it has the darker one of
the user's two colours, which is usually black. In a window with menus, or with the line at the
bottom that `tt_set_help()` and `tt_set_status()` make, that does not happen, because those cannot
be hidden.

```c
int tools = tt_grid(window, 3);

tt_picture(window);
while (tt_wait(&event, -1) > 0)
    if (event.type == TT_EVENT_FULLSCREEN)
        tt_set_shown(tools, !event.value);
```

The place for the picture gets its new size only after that. So make the picture when
`TT_EVENT_SIZE` comes, as always.

### One copy of a program

```c
int tt_hand_over(const char *program, const char *const *files, int count, int wait);
int tt_handed(int item, int number, char *buffer, int size);
int tt_handed_done(int item);
```

A program for documents should not start again for each file. With `tt_hand_over()`, a second
start gives its files to the copy that runs already, and ends:

```c
#include <stdio.h>
#include <twotone.h>

static void open_file(int window, const char *path)
{
    tt_set_text(window, path); /* a real program does more here */
}

int main(int count, char **arguments)
{
    const char *const *files = (const char *const *)arguments + 1;
    char path[4096];
    tt_event event;
    int window;

    if (tt_init(TT_API_1) != 0)
        return 1;
    if (tt_hand_over("garden-planner", files, count - 1, 0) == 1) {
        tt_quit(); /* another copy has them */
        return 0;
    }
    window = tt_window("Garden planner", TT_COLOURS_2);
    for (int i = 0; i < count - 1; i++)
        open_file(window, files[i]);
    tt_show(window);
    while (tt_wait(&event, -1) > 0 && event.type != TT_EVENT_CLOSE)
        if (event.type == TT_EVENT_HANDED) {
            for (int i = 0; i < event.value; i++)
                if (tt_handed(event.item, i, path, sizeof path) < (int)sizeof path)
                    open_file(window, path);
            tt_handed_done(event.item);
            tt_present(window);
        }
    tt_quit();
    return 0;
}
```

There is one copy for each user and each display. The paths arrive complete, because the first
copy may run in another folder. If nobody has given files to the second start, `event.value` is 0,
and the user only wants to see the window. A copy that does not answer within a second counts as
stuck: then `tt_hand_over()` returns 0, and the program opens the files itself.

If the last number is 1, the second start waits until the first copy calls `tt_handed_done()` for
its files. That is what `git` needs, for instance, when it starts an editor. So call that function
only when the user has closed the document, and always call it at some time.

## 5. Where things stand

You never say where something stands. Items stand **below each other**, in the order in which
you make them. The first argument, the parent, is what the item lies in: a window, a dialog, or
one of these:

```c
int tt_grid(int parent, int columns);
int tt_panel(int parent, const char *title);
int tt_scroll(int parent, const char *title);
int tt_pages(int parent);
int tt_page(int pages, const char *title);
int tt_line(int parent);
```

- `tt_grid()` fills its columns row by row: with 3 columns, the fourth item begins the second
  row. All cells have the same size. So a grid with two columns is how two things come beside each
  other. There is no function for an empty cell: use `tt_label(grid, "")`.
- `tt_panel()` is a frame with a title, or without one if it is `""`.
- `tt_scroll()` is a panel that can be lower than what is in it.
- `tt_pages()` has tabs. Its pages are made with `tt_page()`, and things are put into a page.
- `tt_line()` separates what is above from what is below.

What stands directly in a window, a panel or a page is as wide as that. They can lie in each
other, up to 8 deep. How large everything is follows from the texts and from
the font. These functions change that:

```c
int tt_weight(int item, int columns, int rows);
int tt_span(int item, int columns, int rows);
int tt_set_size(int item, int width, int height);
int tt_window_size(int window, int *width, int *height);
int tt_set_optional(int item, int optional);
int tt_set_shown(int item, int shown);
```

- `tt_weight()` says who gets the space that is left over. Without it, all cells of a grid are
  equal. As soon as one item in a grid has a weight, each column is only as wide as it has to be,
  and the rest goes to those with a weight: 1 and 3 share it as one to three. The same for rows.
  Outside of a grid, only the rows count: `tt_weight(table, 0, 1)` gives a table the height that
  is left over when the window grows. A grid gets some of the height only if something in it has a
  weight for the rows, or if nothing in it has any weight.
- `tt_span()` lets an item cover several cells.
- `tt_set_size()` gives a least size to lists, tables, logs, text areas, scrolled areas and
  pictures, with their frame. A scrolled area takes about 140 by itself, if there is more in it, and
  can also be told to take less, down to about half of that. For a window it is the size that it
  opens with, but it never opens smaller than what is in it needs. Later the user, or the desktop, can make it smaller than that.
  Then something is cut off, or lies over something else.
- `tt_window_size()` tells how large a window is now. Keep it, and give it to `tt_set_size()` at the
  next start. In fullscreen it is the size of the screen: do not keep that one.
- A scrolled area without a title that is all a page of `tt_pages()` holds has no frame of its
  own, and its bar stands at the edge of the page. So a page with a lot in it scrolls in a small
  window.
- `tt_set_optional()`: this item goes away while the window is too narrow for all. Buttons with a
  symbol lose their text then, see `tt_set_symbol()` in [chapter 6](#6-parts-to-press-and-choose).
- `tt_set_shown(item, 0)` hides an item with all that is in it, and 1 shows it again. While it is
  hidden, it takes no room, and neither the pointer nor a key reaches it. If it had the keyboard,
  nothing has it afterwards. The others keep their columns and rows, and in a grid whose cells are
  all equal, the empty cell stays, too. It is not for windows, pages and menus.

`tt_span()` and `tt_set_optional()` are only for what stands directly in a grid.

**If nothing has a weight**, the height that is left over goes to panels, scrolled areas, pages,
text areas, lists, tables, logs, pictures, and grids whose cells are all equal, to each the same.
If you do not want a panel to grow, give a weight to something else; an empty label will do.

**A text that gets longer moves other things.** If a label needs one more line, everything below
it goes down. Where the user must find a button without looking, put the text that changes below
it, or in a `tt_display()` or a field that is read only, which always have one line.

The sizes are **logical units**. On a usual screen that is one pixel, on a fine one it is two or
three. A letter is 8 units wide, a line of text is 16 high. For a height that shows 5 rows: a row
of a list has 36, of a table 34 and its headings 36, of a log 22, of a text area 24. Add 4 for the
frame, and 20 for that of a log or a text area. A button has 44, a field 40, a checkbox 32, a
title of a panel 28, the menu bar and the line of help 34 each. 12 lie between two things, and 14
between them and the edge.

A label with a field beside it that takes the rest, and two buttons of the same size below:

```c
int form = tt_grid(window, 2);
int buttons;

tt_label(form, "Name");
tt_weight(tt_field(form, ""), 1, 0);
tt_label(form, "Town");
tt_field(form, "");

buttons = tt_grid(window, 2);
tt_button(buttons, "Save");
tt_button(buttons, "Cancel");
```

### Tabs for documents

```c
int tt_set_tabs(int pages, int flags);
int tt_page_at(int pages, int number);
int tt_remove_page(int page);
```

Usual tabs are always the same. For documents that come and go, add these flags together:

| | |
|---|---|
| `TT_TABS_CLOSE` | a cross on each tab |
| `TT_TABS_NEW` | a + behind the last one |
| `TT_TABS_HIDE_ONE` | no tabs as long as there is only one page |

The cross only sends `TT_EVENT_TAB_CLOSE` with the page, as the middle button on the tab does. Ask
the user what should be saved, and then call `tt_remove_page()`: it forgets the page and all that is
in it. `tt_set_text()` gives a page another title.

```c
int pages = tt_pages(window);

tt_set_tabs(pages, TT_TABS_CLOSE | TT_TABS_NEW | TT_TABS_HIDE_ONE);
tt_area(tt_page(pages, "notes.txt"), "");
while (tt_wait(&event, -1) > 0) {
    if (event.type == TT_EVENT_TAB_NEW) {
        int area = tt_area(tt_page(pages, "Untitled"), "");
        tt_set_value(pages, tt_count(pages) - 1); /* opens it */
        tt_set_focus(area);
    }
    if (event.type == TT_EVENT_TAB_CLOSE)
        tt_remove_page(event.item);
}
```

`tt_value()` is the number of the open page, and `tt_page_at()` says which page that is. The
numbers of those behind a page change when it is removed, but the handles stay as they are.

A command belongs to the page that was open when the user gave it. After your program was busy,
several clicks and keys can wait, and `tt_value()` already knows the last of them. So remember
`event.value` when `TT_EVENT_CHANGE` comes: it is the handle of the page that was opened then.
If your program has opened a page itself in the meantime, or removed this one, another page is open
now. So ask `tt_value()` again as soon as no event waits any more, when `tt_wait(&event, 0)` is 0.

Long titles are shortened, and arrows appear at both ends of the row if there are too many tabs. The
user can also change the page with Ctrl+Tab, or with Ctrl and Page Up or Page Down, and Alt+1 to
Alt+9 open one of the first nine (where digits need AltGr, the number pad does it, too). If such
pages are all that the window holds, they fill it to its edges, and so does a text area, a list, a
table, a log or a picture that is alone on its page.

## 6. Parts to press and choose

```c
int tt_button(int parent, const char *text);
int tt_set_symbol(int button, int symbol, int place);
int tt_check(int parent, const char *text);
int tt_options(int parent, int columns);
int tt_dropdown(int parent);
int tt_slider(int parent);
int tt_progress(int parent);

int tt_set_enabled(int item, int enabled);
int tt_set_value(int item, int value);
int tt_value(int item, int *value);
int tt_set_range(int item, int least, int most, int step);
```

**The frame** with a second line around it shows where the keyboard is. A chosen row is black
while the keyboard is in its list, and has only an outline while it is elsewhere.

**A symbol on a button:** `TT_SYMBOL_PREVIOUS`, `TT_SYMBOL_NEXT` or `TT_SYMBOL_FULLSCREEN`, and
`TT_SYMBOL_NONE` takes it away. It stands in front of the text with `TT_SYMBOL_BEFORE`, behind it
with `TT_SYMBOL_AFTER`, and instead of it with `TT_SYMBOL_ALONE`. While the window is too narrow for
everything, all its buttons with a symbol show only that, and items with `tt_set_optional()` are
away. Where all columns of a grid are equal, each stays as wide as the widest button, so let one of
them grow with `tt_weight()`, as below, and the others take only the room that they need. Give each
of these buttons a text in any case, and with `tt_set_help()` a line that explains it:

```c
int tools = tt_grid(window, 3);
int previous = tt_button(tools, "Previous");
int next = tt_button(tools, "Next");

tt_set_symbol(previous, TT_SYMBOL_PREVIOUS, TT_SYMBOL_BEFORE);
tt_set_symbol(next, TT_SYMBOL_NEXT, TT_SYMBOL_AFTER);
tt_set_help(previous, "Shows the previous picture");
tt_weight(tt_label(tools, ""), 1, 0);
```

A button sends `TT_EVENT_PRESS`. All others have a value, which is a whole number, and send
`TT_EVENT_CHANGE` when the user has changed it:

| Part | Its value |
|---|---|
| `tt_check()`, a box that can be ticked | 1 or 0 |
| `tt_options()`, several options that can all be seen, in so many columns | the number of the chosen one, from 0, or -1 for none |
| `tt_dropdown()`, the same, but only the chosen one is seen | the same |
| `tt_slider()`, a handle to move | from 0 to 100, or what `tt_set_range()` says |
| `tt_progress()`, how much is done; the user cannot change it | the same; or -1 each time when some more is done, and the end is not known |
| `tt_pages()` | the number of the open page, from 0 |
| `tt_number()`, see chapter 7 | the number |
| `tt_list()` and `tt_table()`, see chapter 8 | the number of the chosen row, or -1 |

Options and drop-down lists are empty at first. `tt_add()` adds an entry:

```c
int size = tt_dropdown(window);
int chosen;

tt_add(size, "Small");
tt_add(size, "Large");
tt_set_value(size, 0);

while (tt_wait(&event, -1) > 0) {
    if (event.type == TT_EVENT_CLOSE)
        break;
    if (event.type == TT_EVENT_CHANGE && event.item == size && tt_value(size, &chosen) == 0)
        printf("Number %d is chosen now\n", chosen);
}
```

If your program does not agree with a change, it sets the old value again. Several changes in a
short time can come as one event, so always read the value and never count events.

`tt_set_enabled(item, 0)` takes a part out of use: it is drawn with dots, and the user cannot
press it. It works for entries of menus, too. If the keyboard is at that part, it stays there, and
the user has to press Tab: better go on with `tt_set_focus()`, for instance after a button "Save"
that has nothing more to do.

## 7. Text

```c
int tt_label(int parent, const char *text);
int tt_display(int parent, const char *text);
int tt_field(int parent, const char *text);
int tt_password(int parent);
int tt_number(int parent, int places);
int tt_area(int parent, const char *text);
int tt_read_text(int area, int fd);

int tt_set_text(int item, const char *text);
int tt_text(int item, char *buffer, int size);
int tt_set_read_only(int item, int read_only);
int tt_set_valid(int item, int valid);
int tt_set_hint(int item, const char *hint);
int tt_set_unit(int item, const char *unit);
int tt_set_number_buttons(int item, int shown);
```

| Part | |
|---|---|
| `tt_label()` | text to read. If it is too long for one line, it takes several. `\n` begins a new one. A word that is longer than a line, such as a path, ends with dots |
| `tt_display()` | one line in large letters, at the right, as on a pocket calculator |
| `tt_field()` | one line that the user writes |
| `tt_password()` | the same, with dots instead of letters |
| `tt_number()` | a number, with buttons for one step down and up |
| `tt_area()` | many lines that the user writes |

Selecting, copying, undoing (Ctrl+Z) and letters with accents work by themselves. `tt_set_text()`
changes the text of all these except a number; of buttons, too, and of a window it changes the
title.

`tt_text()` copies the text into your memory and returns how many bytes it has, without the 0 at
its end. If your memory is too small, you get as much as fits. To get all of it, ask first:

```c
int length = tt_text(field, NULL, 0);
char *text = length < 0 ? NULL : malloc((size_t)length + 1);

if (text != NULL && tt_text(field, text, length + 1) >= 0)
    puts(text);
free(text);
```

A field sends `TT_EVENT_CHANGE` with each change, and `TT_EVENT_ACTIVATE` when the user presses
Enter. While the text is not acceptable, call `tt_set_valid(field, 0)`: that shows a sign in the
field and does nothing else. `tt_set_hint()` is shown while a field is empty. After
`tt_set_read_only(item, 1)`, the user can select and copy the text, but not change it.

**A text area** has no limit but the memory. It keeps every byte: control characters and bytes that
are not UTF-8 are shown as a box, and a line can end with `\n` or with `\r\n`. What the user types
and pastes gets the same line breaks as most of the lines. To show a file, let the area read it:

```c
int area = tt_area(window, "");
int file = open("notes.txt", O_RDONLY);

if (file >= 0) {
    tt_read_text(area, file); /* returns at once */
    close(file);
}
```

The window stays alive, and the text appears as it comes in. Until `TT_EVENT_LOADED` arrives, the
user cannot change it, and **you must not save it: it may not be all of the file.** `event.value` is
0 then, or an error: `TT_ERROR_MEMORY`, or `TT_ERROR_SYSTEM` if the file could not be read to its end.
After an error the area is empty. `tt_set_text()` stops the reading, and no event comes.

### An editor

```c
int tt_text_state(int area, tt_text_info *info);
int tt_text_part(int area, int64_t from, void *buffer, int size);
int tt_select(int area, int64_t from, int64_t to);
int tt_go_to_line(int area, int64_t line);
int tt_replace(int area, const tt_range *ranges, int count, const char *text);
int tt_edit(int item, int command);
int tt_set_saved(int area);
int tt_set_wrap(int area, int wrap);
int tt_set_line_ending(int area, int ending);
int tt_set_line_height(int area, int height);
```

All these are for text areas. A place in the text is a number of bytes from its start. Lines and
columns begin with 1. A line ends with a line break, and not where the area breaks it on the
screen.

`tt_text_state()` fills a `tt_text_info` with all that a line below the text can show: `length`,
`cursor`, `from` and `to` of the selection, `line`, `column`, `lines`, `invalid` (bytes that are not
UTF-8), `line_ending`, `mixed` line endings, and whether it is still `loading`. `possible` says what
the user could do now, for the menu. `changed` is 1 while the text is not the one that was saved,
also after Undo. Call it when `TT_EVENT_CURSOR` comes, which is once after each change:

```c
int area = tt_area(window, "");
int below = tt_label(window, "Line 1, column 1");
tt_text_info info;
char text[100];

while (tt_wait(&event, -1) > 0)
    if (event.type == TT_EVENT_CURSOR && tt_text_state(area, &info) == 0) {
        snprintf(text, sizeof text, "Line %lld, column %lld%s", (long long)info.line,
                 (long long)info.column, info.changed ? ", not saved" : "");
        tt_set_text(below, text);
    }
```

In a very large text, `column` and `invalid` can be -1 for a moment: not known yet.

**To save**, copy one part after the other, and say when it is done:

```c
char bytes[65536];
int64_t done = 0;
int count;
FILE *file = fopen("notes.txt", "wb");

while (file != NULL && (count = tt_text_part(field, done, bytes, sizeof bytes)) > 0 &&
       fwrite(bytes, 1, (size_t)count, file) == (size_t)count)
    done += count;
if (file != NULL && fclose(file) == 0 && done == tt_text(field, NULL, 0))
    tt_set_saved(field);
```

(A real program writes into a new file beside the old one, and renames it at the end.)

**To search**, look through the parts in the same way, and show what you have found with
`tt_select()`. `tt_go_to_line()` puts the cursor at the start of a line. **To replace**, put all
places into an array of `tt_range`, in their order. The user can undo all of it in one step:

```c
tt_range places[] = {{0, 3}, {20, 23}}; /* bytes 0 to 2, and 20 to 22 */

if (tt_replace(field, places, 2, "new") != 0)
    puts("They are not in their order, or not all in the text.");
```

`tt_edit()` does what the user's keys do, for the entries of a menu, also in a field:
`TT_EDIT_UNDO`, `TT_EDIT_REDO`, `TT_EDIT_CUT`, `TT_EDIT_COPY`, `TT_EDIT_PASTE`, `TT_EDIT_DELETE` or
`TT_EDIT_SELECT_ALL`. The same names stand in `possible`, added together.

`tt_set_wrap(area, 0)` stops breaking long lines; then there is a second scroll bar.
`tt_set_line_ending()` with `TT_LINES_LF` or `TT_LINES_CRLF` changes the ends of all lines at once.
`tt_set_font()` and `tt_set_line_height()` are for this area only.

### Numbers

**A number** has digits after the comma, but its value is a whole number of the last digit. With
one place, 19.5 is the value 195:

```c
int width = tt_number(window, 1);

tt_set_range(width, 0, 2500, 5); /* 0.0 to 250.0, in steps of 0.5 */
tt_set_value(width, 195);        /* 19.5 */
```

The two buttons, Ctrl with the arrows up and down, or the wheel while the number has the keyboard
change it by one step, from the value that is there. The user can also type a value between the
steps.

`tt_set_unit(width, "%")` shows a unit behind the number, inside the frame. The user does not have
to type it. Where several numbers stand close together, `tt_set_number_buttons(width, 0)` takes the
two buttons away; the keys and the wheel still work.

What the user types counts when it is finished: with Enter, by going elsewhere, or by pressing a
button or its key. Then `TT_EVENT_CHANGE` comes first, and after it the event of the button. A
value outside of the range never counts. While it stands there, the field shows a sign, and Enter
does nothing. **If the user goes elsewhere or presses a button, the old number comes back,** and
your program hears nothing of it: whoever types 900 where 600 is the most, and presses "Start",
starts with the number from before. So write the range beside the field, and show what your
program is going to do with the number. If a wrong number can do harm, do not use `tt_number()`
for it: [chapter 14](#14-programs-that-move-something) has another way.

## 8. Lists, tables and logs

```c
int tt_list(int parent);
int tt_table(int parent, int columns);
int tt_log(int parent, int lines);

int tt_add(int item, const char *text);
int tt_remove(int item, int entry);
int tt_clear(int item);
int tt_count(int item);
int tt_set_cell(int item, int entry, int column, const char *text);
int tt_cell(int item, int entry, int column, char *buffer, int size);
int tt_set_tag(int item, int entry, int tag);
int tt_tag(int item, int entry, int *tag);
int tt_set_entry_enabled(int item, int entry, int enabled);
int tt_set_entry_heading(int item, int entry, int heading);
int tt_set_entry_line(int item, int entry, int line);
int tt_set_entry_item(int options, int entry, int item);
```

**A row is not a handle.** Rows have the numbers 0, 1, 2 and so on. `tt_add()` puts a row at the
end and returns its number. `tt_remove()` takes one away, and all rows after it get a number that
is one less. To find your own data again, give a row a number of yours with `tt_set_tag()`: it
stays with the row, and `tt_tag()` reads it. `tt_count()` says how many rows there are. These
functions also work with options and drop-down lists.

The user cannot choose a row after `tt_set_entry_enabled(list, row, 0)`. In a list,
`tt_set_entry_heading(list, row, 1)` makes a row the title of those below it. In a drop-down list,
`tt_set_entry_line(list, row, 1)` draws a line above an entry, where another group begins, and
`tt_set_cell(list, row, 1, "usual")` puts a second text at the right of an entry. It is seen while
the list is open.

`tt_set_entry_item(options, 2, field)` puts a field, a number, a drop-down list or a button behind
an option, as in `( ) At [22:30]`. The item must be in the same grid as the options, and gives up
its own cell there. Options can have one such item. The two know nothing of each other: if typing
in the field shall choose its option, set the value of the options when `TT_EVENT_CHANGE` comes
from the field.

In a table, `tt_add()` sets the text of the first column, and `tt_set_cell()` that of the others.
`tt_cell()` reads them, in the same way as `tt_text()`, and in a list with column 0:

```c
int table = tt_table(window, 2);
int row;

tt_set_column(table, 0, "Town", TT_COLUMN_SORT_TEXT);
tt_set_column(table, 1, "Metres", TT_COLUMN_RIGHT | TT_COLUMN_SORT_NUMBER);
row = tt_add(table, "Vilnius");
tt_set_cell(table, row, 1, "112");
row = tt_add(table, "Klaipėda");
tt_set_cell(table, row, 1, "21");
tt_set_size(table, 300, 200);
tt_weight(table, 0, 1);
```

`tt_set_value()` chooses a row and scrolls to it, with the rows before and after it if there is
room. A click or the arrow keys choose one, too:
`TT_EVENT_CHANGE`, and `tt_value()` says which row. Enter or two clicks send `TT_EVENT_ACTIVATE`:
that is the moment to open something. After `tt_clear()` or when the chosen row was removed, the
value is -1.

```c
int tt_set_column(int table, int column, const char *heading, int flags);
int tt_sort(int table, int column, int descending);
int tt_sorted(int table, int *descending);
int tt_set_order(int item, const int *entries, int count);
int tt_compare_names(const char *a, const char *b);
int tt_set_multiple(int item, int multiple);
int tt_set_selected(int item, int entry, int selected);
int tt_selected(int item, int entry);
int tt_set_careful(int item, int careful);
```

**Sorting.** With `TT_COLUMN_SORT_TEXT` or `TT_COLUMN_SORT_NUMBER`, the user can press the heading
of a column, and the table does the rest. Only the places change: **a row keeps its number.** So
the number can be the place in an array of yours, and `tt_add()` still returns the next number,
although the new row is shown at its place in the order. With `TT_COLUMN_SORT_OWN`, your program
gets `TT_EVENT_SORT`, asks `tt_sorted()` for the column, and gives the new order with
`tt_set_order()`. Your program can do the same with `tt_sort()`. Texts are sorted as the language
of the user does it. The order stays after `tt_clear()`, for the rows that you add then. All
headings are underlined, also those that cannot be pressed. The columns are as wide as the texts
in them, so they can move when the rows change.

**Names of files** are best sorted with `tt_compare_names()`. It compares two of them, as `strcmp()`
does, but in the order of the user's language and with the numbers by their value. The file window
shows its names in the same order. The columns that a table sorts by itself do not do that: give
such a column `TT_COLUMN_SORT_OWN`, and sort with this function.

```c
if (tt_compare_names("photo2", "photo10") < 0)
    puts("photo2 comes first");
```

**Several rows** can be chosen after `tt_set_multiple(list, 1)`. The user does it with Ctrl or
Shift and a click, with Shift and the arrows, with Ctrl and the arrows and then Ctrl and Space, or
with Ctrl+A for all. Go through all rows and ask `tt_selected()` for each. `tt_value()` is only
one of them, usually the last one that the user went to. `tt_set_value()` chooses one row and no
other, so call it before `tt_set_selected()`.

**If choosing already does something**, for instance starts a song, call `tt_set_careful(list,
1)`. Then the arrow keys only look around, and nothing is chosen until Enter, Space or a click.

**A log**, made with `tt_log()`, is for lines that only the program writes. `tt_add()` puts one at
the end, and when there are more than `lines`, the oldest goes.

## 9. Menus, keys and help

```c
int tt_menu(int window, const char *title);
int tt_menu_item(int menu, const char *text);
int tt_submenu(int menu, const char *text);
int tt_context_menu(int item);
int tt_set_key(int item, int key, int modifiers);
int tt_set_focus(int item);
int tt_set_help(int item, const char *text);
int tt_set_status(int window, const char *text, const char *notice);
```

```c
int file = tt_menu(window, "File");
int save = tt_menu_item(file, "Save");
int quit;

tt_line(file);
quit = tt_menu_item(file, "Quit");
tt_set_key(save, 's', TT_CTRL);
tt_set_key(quit, 'q', TT_CTRL);
```

An entry of a menu sends `TT_EVENT_PRESS` like a button. `tt_check()` in a menu is an entry that
can be ticked. `tt_context_menu()` makes the menu for the right button, for one item or for a
whole window; fill it in the same way. If the user opens it on a row of a list, that row is
chosen first, unless it is one of several that are chosen already: then all stay chosen.

`tt_submenu()` is an entry that opens a menu of its own beside it. Fill it like a menu.

Fields, numbers and text areas have a menu for the right button already, with Undo, Cut, Copy,
Paste, Delete and Select All. A menu that you give to such a part comes in place of it, and a menu of
the whole window does not.

**With the keyboard**, F10 or Alt opens the menus, and Shift+F10 or the Menu key the context menu
of the part that has the keyboard. Pictures and labels never have it. If they have a context menu,
its entries need keys of their own, or have to be in another menu as well.

`tt_set_key()` is for buttons, checkboxes and entries of menus. The key is a letter, such as
`'s'`, or one of these:

`TT_KEY_ENTER`, `TT_KEY_ESCAPE`, `TT_KEY_TAB`, `TT_KEY_BACKSPACE`, `TT_KEY_DELETE`,
`TT_KEY_INSERT`, `TT_KEY_LEFT`, `TT_KEY_RIGHT`, `TT_KEY_UP`, `TT_KEY_DOWN`, `TT_KEY_HOME`,
`TT_KEY_END`, `TT_KEY_PAGE_UP`, `TT_KEY_PAGE_DOWN`, `TT_KEY_MENU`, and `TT_KEY_F1`; `TT_KEY_F1 +
1` is F2, up to F12.

`modifiers` is 0, or `TT_CTRL`, `TT_ALT` and `TT_SHIFT` added together. An item can have up to 4
keys. If two items have the same one, only one of them hears of it. That is fine for a button and
the entry of a menu that does the same: give both the key, and do the same for both.

While the user writes in a field, everything that is needed for writing goes into the field and
not to buttons: letters, Backspace, **Delete**, the keys that move the cursor, and Ctrl with A, C,
V, X, Y and Z. While a menu or a drop-down list is open, it gets all keys, and those of your
buttons do nothing, except for a stop button.

A key that nothing uses comes as `TT_EVENT_KEY`. A letter has its Unicode number there. **Look at
`event.window`, too:** while a question, a file or a font window is open, its keys come as well, with the
question as the window.

The user goes from one part to the next with Tab. `tt_set_focus()` puts the keyboard somewhere,
for instance into the first field. That also works before `tt_show()`. `tt_set_help()` explains a
part in a line at the bottom of the window, which is seen while the user is at that part. The line
is there as soon as one part has such a text, and is empty for the others. Keep it
short: it does not make the window wider, and ends with dots.

`tt_set_status()` puts something of your own into the same line, such as "Line 1, column 1", and at
the right, on black, a notice that must not be missed, or `""`. An explanation covers the text while
the user is at a part that has one, but never the notice.

**Escape** has work of its own: it closes a menu or a list, and brings the old value back while a
number is being typed. If none of that is there, it presses a button that has it as its key, and
without such a button it closes a dialog. For a stop button this is different, see
[chapter 14](#14-programs-that-move-something).

## 10. Asking the user

```c
int tt_about(int window, const char *product, const char *version, const char *notice);
int tt_ask(int window, const char *title, const char *text, const char *first,
           const char *second, const char *third);
int tt_ask_line(int window, const char *title, const char *text);
int tt_ask_file(int window, int what, const char *title, const char *start, const char *filters);
int tt_ask_font(int window, const char *title, const char *name, int size, int flags);
int tt_answer(int question, char *buffer, int size);
int tt_add_place(const char *folder);
int tt_trash(const char *path, char *entry, int size);
int tt_take_back(const char *entry);
```

`tt_about()` shows a box with the name of your program, and you hear nothing more of it. The
others ask something. They **return at once** with the handle of the question. The answer comes
later, as `TT_EVENT_ANSWER`, where `event.item` is that handle:

```c
int question = tt_ask(window, "Delete", "Delete this picture for ever?", "Delete", "Keep", NULL);

while (tt_wait(&event, -1) > 0) {
    if (event.type == TT_EVENT_ANSWER && event.item == question) {
        if (event.value == 1)
            puts("deleted");
        break;
    }
}
```

The window has to be shown already.

- `tt_ask()` has one to three buttons; give `NULL` for those that you do not need. The value is
  1, 2 or 3, or 0 if the user closed the question. The last button has the keyboard at first, so
  put there what does no harm. The box always has a sign with "!".
- `tt_ask_line()` asks for one line of text. The value is 1, or 0 if the user did not want to.
- `tt_ask_file()` asks for `TT_FILE_OPEN`, `TT_FILE_SAVE` or `TT_FILE_FOLDER`. `start` is a
  folder that ends with `/`, or a whole path, or only a name such as `"plants.txt"`, or `NULL`.
  Without a folder it begins where the user was last, or at home. `filters` is `NULL` for all
  files, or has a line for each kind.

After an answer of 1, `tt_answer()` gives the line or the path, in the same way as `tt_text()`.
Do it **before the next `tt_wait()`**, because then the question is gone.

```c
char path[4096];
int question = tt_ask_file(window, TT_FILE_OPEN, "Open a text", NULL,
                           "Texts (*.txt *.md)\nAll files (*)");

while (tt_wait(&event, -1) > 0) {
    if (event.type == TT_EVENT_ANSWER && event.item == question) {
        if (event.value == 1) {
            int length = tt_answer(question, path, sizeof path);
            if (length >= 0 && length < (int)sizeof path) /* not cut */
                printf("open %s\n", path);
        }
        break;
    }
}
```

The user has already been asked whether a file that exists may be replaced. Nothing is added to
the name: if the user writes `list`, the file is `list` and not `list.txt`. `tt_add_place()` adds
a folder of yours to the places at the left of the file window.

`tt_ask_font()` lets the user choose a font, with a sample. `name` and `size` say what your program
uses now. The value of the answer is the size, or 0, and `tt_answer()` gives the name. Both go into
`tt_set_font()` as they are:

```c
char name[1000] = ""; /* the bundled font */
int size = 16;
int area = tt_area(window, "");
int question = tt_ask_font(window, "Font", name, size, TT_FONT_SAME_WIDTH);

while (tt_wait(&event, -1) > 0) {
    if (event.type == TT_EVENT_ANSWER && event.item == question) {
        if (event.value > 0) {
            size = event.value;
            tt_answer(question, name, sizeof name);
            tt_set_font(area, name, size);
        }
        break;
    }
}
```

Save the name and the size, and give them back when your program runs again. If that font is gone by
then, `tt_set_font()` takes the bundled one and returns 1. With `TT_FONT_SAME_WIDTH` the window shows
at first only fonts whose letters all have the same width. The user can change that.

**Better than a question is a way back.** `tt_trash()` moves a file or a folder to the trash of the
desktop, and `tt_take_back()` brings it back to where it was. Then your program does not have to ask
before it removes something:

```c
char entry[4096];
int result = tt_trash("/home/user/wood-elf.jpg", entry, sizeof entry);

if (result == TT_ERROR_SYSTEM)
    perror("It was not deleted");
else if (result < 0)
    printf("It was not deleted: %s\n", tt_error_text(result));

/* later, when the user presses "Undo" */
if (entry[0] != '\0' && tt_take_back(entry) == TT_ERROR_SYSTEM)
    perror("It is still in the trash");
```

Keep `entry` for as long as the user can undo it, one for each file. Neither function ever replaces
or deletes anything: if there is a new file with the old name by then, the other one stays in the
trash. A file on another disk goes to the trash on that disk, so it is quick also for large files.
Where there can be none, such as on many disks in a network, the file stays, and `errno` says why.
It is the trash of [freedesktop.org](https://specifications.freedesktop.org/trash/latest/), which
file managers show, too.

## 11. Pictures, colours, fonts and icons

```c
int tt_picture(int parent);
int tt_picture_size(int item, int *width, int *height);
int tt_set_picture(int item, int format, int width, int height, int stride, const void *pixels);
int tt_set_pointer(int picture, int on);
int tt_copy_picture(int format, int width, int height, int stride, const void *pixels);
int tt_offer_picture(void);
int tt_copy_text(const char *text);
int tt_set_colours(int item, int background, int text);
int tt_set_font(int item, const char *name, int size);
int tt_set_icon(int width, int height, int stride, const void *bits);
```

**Pictures.** `tt_picture()` makes an empty place; give it a size with `tt_set_size()` or
`tt_weight()`. The library neither scales nor converts. So wait for `TT_EVENT_SIZE`, ask
`tt_picture_size()` how many real pixels there are, and draw exactly so many:

```c
int place = tt_picture(window);
int width, height;

tt_set_size(place, 200, 100);
tt_show(window);
while (tt_wait(&event, -1) > 0 && event.type != TT_EVENT_CLOSE) {
    if (event.type == TT_EVENT_SIZE && event.item == place &&
        tt_picture_size(place, &width, &height) == 0 && width > 0 && height > 0) {
        int stride = (width + 7) / 8;
        unsigned char *bits = calloc((size_t)stride, (size_t)height);
        if (bits == NULL)
            break;
        for (int y = 0; y < height; y += 4) /* lines */
            memset(bits + y * stride, 0xFF, (size_t)stride);
        tt_set_picture(place, TT_PICTURE_BITS, width, height, stride, bits);
        free(bits);
    }
}
```

A hidden place has the size that it had last. So you can change its picture then, too, and it is
there when the place is shown again. If the size is another one by then, `TT_EVENT_SIZE` comes.

One item can lie on the picture, for instance a grid with buttons: make it with the picture as its
parent. It stands at the bottom in the middle, on paper, and is as large as it needs to be. The
place is then at least large enough for it. `tt_set_shown()` takes it away and brings it back; the
picture stays as it is. A second item gives `TT_ERROR_FULL`.

After `tt_set_pointer(place, 1)` the program hears what the user does with the pointer on the
picture, for instance to zoom it or to move it about:

| `event.type` | `event.value` | |
|---|---|---|
| `TT_EVENT_POINTER` | `TT_POINTER_MOVE` | it has moved, and no press is going on |
| | `TT_POINTER_PRESS` | the left button, or a finger, went down |
| | `TT_POINTER_DRAG` | it has moved with the button down |
| | `TT_POINTER_RELEASE` | the button is up again, or something has come between, such as a menu |
| `TT_EVENT_WHEEL` | `TT_WHEEL_NOTCH` for one notch down, less than 0 for up | two fingers send less than a notch |

`event.x` and `event.y` are pixels of the place, not logical units, and start at its upper left
corner. With the button down they can be outside of it. Moves that wait one after the other become
one event, and so do turns of the wheel, added up. Each press has its release, unless the picture is
removed, its window closed, or `tt_set_pointer(place, 0)` called in the meantime:

```c
static int from_x, from_y;  /* where the pointer was */
static int left, top;       /* where the picture begins in its place */

if (event.type == TT_EVENT_POINTER && event.value == TT_POINTER_PRESS) {
    from_x = event.x;
    from_y = event.y;
} else if (event.type == TT_EVENT_POINTER && event.value == TT_POINTER_DRAG) {
    left += event.x - from_x;
    top += event.y - from_y;
    from_x = event.x;
    from_y = event.y;
}
```

Moves and the wheel are also told over an item that lies on the picture, unless the wheel scrolls
that item. Presses there are not told. While a menu or a dialog is open, nothing is told. The right
button opens the context menu of the picture, if it has one, and so does a long press that stays in
its place: see [chapter 9](#9-menus-keys-and-help).

`TT_PICTURE_BITS` has one bit for each pixel, 1 is ink, and the highest bit of a byte is at the
left. `TT_PICTURE_PHOTO` is the same for photographs, where 1 is always the darker colour.
`TT_PICTURE_RGB` has a `uint32_t` for each pixel, `0xRRGGBB`, and needs a window with
`TT_COLOURS_FULL`. `stride` is the number of bytes from one row to the next. In a window that is
too small, the place can be 0 pixels high, whatever you have asked for. The bits of a PBM file
(`P4`) are the same as those of `TT_PICTURE_BITS`.

**Copying.** `tt_copy_picture()` puts a picture on the clipboard, and `tt_copy_text()` a text, for
instance the name of a file. What the user selects in a field or in a text area needs neither of
them: the user copies that with Ctrl+C.

```c
static const unsigned char arrow[] = {0x18, 0x3C, 0x7E, 0xFF, 0x18, 0x18, 0x18, 0x18};

if (event.type == TT_EVENT_KEY && event.key == 'c' && event.modifiers == TT_CTRL)
    tt_copy_picture(TT_PICTURE_BITS, 8, 8, 1, arrow);
```

- Call them only when the user has asked for it, with a key or a click. Otherwise the desktop may
  refuse it. On X the result is `TT_ERROR_SYSTEM` then. Under Wayland it is 0, because the program
  does not hear of it.
- Other programs get the picture as a PNG file with exactly these pixels, so give the whole picture
  and not only the part that the window shows. The 1 of `TT_PICTURE_BITS` and `TT_PICTURE_PHOTO` is
  black in it, whatever colours the user has chosen. `TT_PICTURE_RGB` needs no window with
  `TT_COLOURS_FULL` here.
- The file is not compressed. In colours it takes 3 bytes of memory for each pixel, until something
  else is copied. A large photo is ready in less than a second on a usual computer, and the windows
  stand still for that time.
- What was copied is gone when your program ends, unless the desktop keeps it.
- A text must be UTF-8 and not empty, and can be of any length. A picture cannot be pasted into a
  field or a text area.

**A large picture** need not be in memory to be copied. `tt_offer_picture()` only says that there
is one. Each time another program wants it, `TT_EVENT_WANTED` comes. Then a helper program of yours
writes it to `event.fd`, as a PNG file:

```c
if (event.type == TT_EVENT_WANTED && fork() == 0) {
    dup2(event.fd, STDOUT_FILENO);
    execl("/usr/libexec/my-program/my-helper", "my-helper", (char *)NULL);
    _exit(1);
}
```

- **Never write it in the loop of the window.** On X it goes through your own program, a part at a
  time, so after the first 64 KB or so you would wait for yourself, for ever. A thread can do it
  instead of a helper, with a copy of the descriptor from `fcntl(event.fd, F_DUPFD_CLOEXEC, 0)`.
- The next `tt_wait()` closes `event.fd`. Don't close it yourself.
- If you do nothing, the other program gets an empty answer. If the helper ends too early, it gets
  half a file, and nothing tells it so.
- The helper waits while the other program is slow. If that one goes away, writing fails with
  `EPIPE`, or `SIGPIPE` ends the helper. On X this also happens when it takes nothing for ten
  seconds.
- The event can come several times, also for two programs at the same time. Some programs that
  remember what was copied ask at once, without the user. So limit how many helpers run at the
  same time, and collect those that have ended with `waitpid()`.
- Keep what the helper needs, such as the open file, until `TT_EVENT_OFFER_OVER`. That event does
  not come when you call `tt_offer_picture()` again, because then only the picture is another one.
  Someone who asked before the end can still be waiting, so `TT_EVENT_WANTED` can come once more
  after it: then do nothing.

**Colours.** Everything has two, ink and paper. They are black on white, unless **the user** has
chosen others for all programs. Your program cannot change that. But in a window with
`TT_COLOURS_FULL`, a single part can have its own pair, such as a warning in white on red:

```c
int full = tt_window("Furnace", TT_COLOURS_FULL);
int warning = tt_label(full, "Too hot");

tt_set_colours(warning, 0xC00000, 0xFFFFFF);
```

A stop button can have colours as well. Where the window has only two, `tt_set_colours()` returns
`TT_ERROR_COLOURS` and changes nothing. `TT_COLOUR_OF_USER` for both takes them away again. Never
let a colour alone say something: not everybody can see it.

**Fonts** can be changed with `tt_set_font()`, on buttons, labels and text areas. `""` is the bundled
font, in size 16 or 32. Another name, such as `"sans"` or `"Liberation Sans:bold"`, is a font of the
system, in size 8 to 200, or the one that is nearest. `"exact:Liberation Sans:Bold"` is exactly this
one, or the bundled font: see `tt_ask_font()` in [chapter 10](#10-asking-the-user).

**The icon.** On X, `tt_set_icon()` gives one to the windows of your program: a picture like
`TT_PICTURE_BITS`, 32 x 32 is a good size. **Under Wayland a program cannot do that.** There the
desktop takes the icon from a file `ID.desktop`, with the ID that you gave to
`tt_set_application()`. It is in `~/.local/share/applications` or `/usr/share/applications`. So a
program for both needs that file, too:

    [Desktop Entry]
    Type=Application
    Name=Garden planner
    Exec=garden-planner
    Icon=garden-planner
    StartupWMClass=garden-planner

The icon itself is `~/.local/share/icons/hicolor/48x48/apps/garden-planner.png`, and others beside
it for more sizes.

## 12. Printing and drawing

```c
int tt_print(int window, const char *name, int flags);
int tt_paper(int print, tt_paper_info *info);
int tt_set_pages(int print, int count, int current);
int tt_page_done(int print);
int tt_draw_area(int on, int width, int height);
int tt_draw_font(int on, const char *name, int size);
int tt_draw_colour(int on, int colour);
int tt_draw_text(int on, int x, int y, const char *text, int length);
int tt_draw_width(int on, const char *text, int length);
int tt_draw_fitting(int on, const char *text, int length, int width);
int tt_draw_line(int on, int x1, int y1, int x2, int y2, int width);
int tt_draw_box(int on, int x, int y, int width, int height, int line);
int tt_draw_picture(int on, int x, int y, int width, int height, int format,
                    int pixels_wide, int pixels_high, int stride, const void *pixels);
```

`tt_print()` opens the print window and returns at once, with a handle for this print. Your program
goes on, and draws a page whenever it is asked for one:

| Event | What to do |
|---|---|
| `TT_EVENT_PAPER` | Read with `tt_paper()` how much room there is on a page, and say with `tt_set_pages()` how many pages that makes. It comes again when the user takes another paper |
| `TT_EVENT_PAGE` | Draw the page `event.value`, the first is 1, and then call `tt_page_done()`. They can come in any order, and more than once |
| `TT_EVENT_PRINTED` | It is over. `event.value` is 1, or 0 if the user has cancelled it, or an error. `tt_answer()` says where it went, or what has failed |

`event.item` is the handle of the print each time. This prints a list of lines:

```c
enum { SIZE = 16 };
static const char *const lines[] = {"flour", "sugar", "butter", "eggs"};
enum { LINES = sizeof lines / sizeof *lines };
static int on_a_page;
tt_paper_info paper;

if (event.type == TT_EVENT_PAPER) {
    tt_paper(event.item, &paper);
    on_a_page = paper.height / SIZE;
    tt_set_pages(event.item, (LINES + on_a_page - 1) / on_a_page, 0);
} else if (event.type == TT_EVENT_PAGE) {
    int first = (event.value - 1) * on_a_page;
    for (int i = first; i < LINES && i < first + on_a_page; i++)
        tt_draw_text(event.item, 0, (i - first) * SIZE, lines[i], -1);
    tt_page_done(event.item);
} else if (event.type == TT_EVENT_PRINTED && event.value < 0) {
    char reason[500];
    tt_answer(event.item, reason, sizeof reason);
    tt_ask(window, "Print", reason, "OK", NULL, NULL);
}
```

`tt_set_pages()` also gets the page that the user is looking at, so that it can be printed alone; 0 if
there is none. If your program does not know how many pages there are without drawing all of them, it
says -1. Then it is asked for one after the other. If it is asked for one that does not exist, it
says how many there are, and then calls `tt_page_done()`.

With `TT_PRINT_SELECTION`, the user can choose to print only what is selected. `selection` in
`tt_paper_info` says whether they did.

**What you draw stays what it is.** A text on the page is text: it can be searched and copied in the
PDF file, and is sharp at any size. So nothing here is made of pixels, and there are no functions for
that.

**Units.** 0, 0 is the upper left corner of the area, and y goes down. The usual units are those of a
window: 96 are an inch, so a text of size 16 is about as large on paper as it is on the screen. `width`
and `height` in `tt_paper_info` are in these units. All numbers are whole ones. If that is too coarse,
`tt_draw_area()` divides the area into as many units of your own as you like:

```c
int print = event.item;
tt_paper_info paper;

/* A plate of 300 x 200 mm, in thousandths of a millimetre, as large as the paper allows. */
tt_draw_area(print, 300000, 200000);
tt_draw_box(print, 0, 0, 300000, 200000, 0);

/* Or everything in its true size. */
tt_paper(print, &paper);
tt_draw_area(print, paper.real_width, paper.real_height);
tt_draw_line(print, 10000, 10000, 60000, 10000, 500); /* 5 cm long, half a millimetre wide */
```

Nothing gets distorted by it: if the area has another shape, some of it stays free. The size of a font
is in these units, too.

**Text.** `tt_draw_font()` takes the names of `tt_set_font()`, but any size. `tt_draw_text()` draws one
line. Its place is the upper left corner of the line, so the next one stands one size further down.
`length` is the number of bytes to draw, or -1 for the whole text.
A long line is broken with `tt_draw_fitting()`, which says how many bytes fit into a width:

```c
int print = event.item;
const char *text = "A long line, which does not fit into 200 units";

tt_draw_font(print, "sans", 20);
for (int y = 0; *text != '\0'; y += 20) {
    int bytes = tt_draw_fitting(print, text, -1, 200);
    if (bytes < 1)
        break; /* an error */
    tt_draw_text(print, 0, y, text, bytes);
    text += bytes;
}
```

The area, the font and the colour hold until you change them. Each page begins with what you have set
while no page was being drawn, so set what holds for all of them after `TT_EVENT_PAPER`. That is also
the time to measure: `tt_draw_width()` and `tt_draw_fitting()` work then, too.

**Lines and boxes.** The width of a line can be 0: as thin as it can still be seen. The line of a box
lies inside of it, and `TT_DRAW_FILLED` instead of its width fills the box.

**Colours and pictures.** `tt_draw_colour()` is for all that follows. In a window with two colours, only
black and white are possible, and only pictures with two colours. `tt_draw_picture()` takes the same
formats as `tt_set_picture()`, and fits the picture into a box of any size. There is no black behind the
white of a picture with two colours: only its ink is drawn.

**Printers.** The window shows the printers that CUPS knows, and "Save as PDF file..." below them. Your
program has nothing to do with that. The library is not linked with CUPS either: a small program,
`twotone-print`, asks the printers, and runs only while a print window is open. If a printer never
answers, your program does not wait for it. If `twotone-print` is missing, or CUPS does not run, the
window says so, and there is still the PDF file.

**What is remembered.** The next print in your program begins with the settings of the last one on the
same printer. If the user ticks "Remember all this for this printer", all programs begin with them, from
then on. What your program has remembered without the box comes first, until it ends. It has nothing to
do with any of that itself. Which pages, and the name of the job, belong to the document, and always
begin anew. After "Cancel", everything is as before. If the settings cannot be written, the window says
so before anything is printed; only if the disk fails while the pages are made, nobody is told, and the
settings are kept by your program alone. The settings are in `~/.config/twotone/print` (or
`$XDG_CONFIG_HOME/twotone/print`), one small text file for each printer and one for PDF files. If the
user deletes one, that printer is as usual again.

**Without printing.** The library can be built without this chapter. Then these functions return
`TT_ERROR_NOT_SUPPORTED`. A program in C can also include `twotone_options.h`, where `TT_HAS_PRINT` is 1
or 0.

## 13. Waiting, threads and other event loops

```c
int tt_wake(void);
int tt_watch(int fd);
int tt_unwatch(int fd);
int tt_descriptors(int *descriptors, int most);
```

**Something at certain times.** There are no timers. Give `tt_wait()` a limit, and look at the
clock yourself. Do not count how often it returns 0: events come in between.

```c
time_t shown = 0;
char text[40];
int result;

while ((result = tt_wait(&event, 200)) >= 0) {
    time_t now = time(NULL);
    if (result == 1 && event.type == TT_EVENT_CLOSE)
        break;
    if (now != shown) {
        strftime(text, sizeof text, "%H:%M:%S", localtime(&now));
        tt_set_text(label, text);
        shown = now;
    }
}
```

**Long work** belongs into a thread of its own. It must not call the library. When it has
something to show, it puts that into memory that both share, as always with threads, and calls
`tt_wake()`. The main thread gets `TT_EVENT_WAKE`, reads it and changes the window. Several calls
can arrive as one event. `tt_wake()` can also be called in a signal handler. End your threads
before `tt_quit()`.

**A pipe, a socket or a serial port:** after `tt_watch(fd)`, `TT_EVENT_DESCRIPTOR` comes when
there is something to read. Read it then, otherwise the event comes again at once. Call
`tt_unwatch()` before you close the file.

**A program that has an event loop already**, such as that of GLib, Qt or asyncio, waits itself:
`tt_descriptors()` says on what. [event-loops.md](event-loops.md) has the rules, and
[`examples/countdown.py`](../examples/countdown.py) is a program of this kind.

## 14. Programs that move something

```c
int tt_set_stop(int item, int stop);
```

If your program moves a machine, read this chapter twice.

**Old commands.** A program can be stuck for some seconds, or the computer was busy. All the keys
and clicks of that time arrive afterwards, at once. The user has given up long ago and may have
a hand in the machine. So look at `event.age`:

- **A command that starts something:** throw it away if it is old, or if its age is -1, not
  known.
- **A stop, or the end of a movement:** never throw it away, however old it is.

```c
enum { TOO_OLD = 500 }; /* milliseconds */

if (event.type == TT_EVENT_PRESS && event.item == stop)
    stop_machine();
else if (event.type == TT_EVENT_PRESS && event.item == start &&
         event.age >= 0 && event.age <= TOO_OLD)
    start_machine();
```

**`tt_set_stop()`** makes a button black where all others are white, so that it is found at once.
That is all it does. **It is not an emergency stop.** An emergency stop is a switch on the
machine that cuts the power, and works without any software: your program, this library, the
display server or the computer can fail at every moment. Do not call a button "emergency stop".

**Give a stop button Escape or a function key.** These count the first time, also while a menu is
open or something is being typed into a number. The same is true for a click on it beside an open
menu. For all other buttons, that first click only closes the menu, and their keys do nothing
until it is closed. **Any other key can get lost:** letters, digits and Space are written into a
field that has the keyboard, Enter ends a number there, and the arrows, Tab, Home, End and the
Page keys move in an open menu.

If a menu has an entry with the same key, the button hears of it. And under Sway it can happen
that a window loses the keyboard while a menu is open; then no key arrives at all until the user
has gone to another window and back. A program for typing, such as ibus, may also need Escape for
itself while the user writes with it. A click always arrives. [known-limits.md](known-limits.md)
has more.

A button does nothing while a dialog is in front of it, or on a page that is not open, and
neither does its key. So a stop button belongs outside of all pages, and a program that moves a
machine should not open dialogs meanwhile. With the pointer, a button sends its event when it is
let go, and with a key when the key goes down. There is no event for the other end: a movement
that lasts as long as a finger is on a button cannot be made with this library.

**A wrong number must not start anything.** After a wrong one, `tt_number()` goes back to the old
one without a word. So take a field, and look at the text yourself when "Start" is pressed:

```c
char typed[20];
char *end;
long seconds;

int length = tt_text(field, typed, sizeof typed);

seconds = length < 0 ? 0 : strtol(typed, &end, 10);
if (length < 1 || length >= (int)sizeof typed || *end != '\0' || seconds < 1 || seconds > 600) {
    tt_set_valid(field, 0); /* and do not start */
    tt_set_focus(field);
} else {
    tt_set_valid(field, 1);
    printf("start for %ld seconds\n", seconds);
}
```

## 15. Other languages

Only `int`, texts and pointers to numbers cross the border to the library. So every language that
can call C can use it, without a layer in between.

- **C++:** include `twotone.h` as it is. [`shopping.cpp`](../examples/shopping.cpp)
- **Python:** with `ctypes`, which every Python has. [`twotone.py`](../examples/twotone.py) is all
  that is needed: copy it beside your program. [`shopping.py`](../examples/shopping.py)
- **Rust:** declare the functions that you use in an `extern "C"` block.
  [`shopping.rs`](../examples/shopping.rs)

The first window in Python, with that `twotone.py`:

```python
import twotone as tt
from twotone import call

call("tt_init", tt.API_1)
window = call("tt_window", "Hello", tt.COLOURS_2)
call("tt_label", window, "This is a window.")
button = call("tt_button", window, "Close")
call("tt_show", window)
while True:
    event = tt.wait()
    if event.type == tt.EVENT_CLOSE or (event.type == tt.EVENT_PRESS and event.item == button):
        break
call("tt_quit")
```

`call()` takes the name of any function in this manual, and raises `tt.Error` when its result is
negative. `None` is `NULL`. All constants are there, without their `TT_`. Instead of the
functions that write into your memory, use these: `text_of(item)`, `answer_of(question)`,
`cell_of(item, entry, column)`, `value_of(item)` and `descriptors()`. Where another function
wants a pointer to a number, look at how `value_of()` does it.

`wait()` without a limit never returns `None`. With a limit, `None` means that the time is over,
so the loop has to go on. A clock:

```python
import time
import twotone as tt
from twotone import call

call("tt_init", tt.API_1)
window = call("tt_window", "Clock", tt.COLOURS_2)
clock = call("tt_display", window, "")
call("tt_show", window)
while True:
    call("tt_set_text", clock, time.strftime("%H:%M:%S"))
    event = tt.wait(200)
    if event is not None and event.type == tt.EVENT_CLOSE:
        break
call("tt_quit")
```

A `tt_event` is 16 numbers of 32 bits, in this order: `type`, `window`, `item`, `key`,
`modifiers`, `x`, `y`, `fd`, `age`, `value`, and six that are 0.

## 16. Errors

| | Number | |
|---|---|---|
| `TT_ERROR_NOT_STARTED` | -1 | `tt_init()` was not called, or failed |
| `TT_ERROR_VERSION` | -2 | the library does not know the version that `tt_init()` was given |
| `TT_ERROR_NO_SERVER` | -3 | no X or Wayland server could be reached |
| `TT_ERROR_SERVER_LOST` | -4 | the server is gone. Save what the user did, then `tt_quit()` |
| `TT_ERROR_MEMORY` | -5 | there is no memory left |
| `TT_ERROR_HANDLE` | -6 | a wrong or old handle, or the wrong kind of item for this function |
| `TT_ERROR_VALUE` | -7 | a number or a text is not acceptable |
| `TT_ERROR_NOT_SUPPORTED` | -8 | not built yet, or left out of this build |
| `TT_ERROR_SYSTEM` | -9 | the operating system refused something |
| `TT_ERROR_STARTED` | -10 | `tt_init()` was called twice |
| `TT_ERROR_FULL` | -11 | too many of something |
| `TT_ERROR_COLOURS` | -12 | colours in a window with two, or on a display that has too few |

After an error nothing has changed, and the program can go on. Only `TT_ERROR_SERVER_LOST` is
final. After `tt_quit()`, a program may call `tt_init()` again.

## 17. Limits

| | At most |
|---|---|
| Windows, with dialogs, questions and an open menu | 64 |
| Depth of items in each other | 8 |
| Menus in each other | 4 |
| Columns of a grid, options or a table | 64 |
| Rows of a list or a table | 1,000,000 |
| Text of a button, a label, an entry or a field | 10,000 bytes |
| Title of a window or a question, its buttons, line of help | 1,000 bytes |
| Text of a log | 1,000,000 bytes |
| Fonts of the system in use at the same time | 64 |
| Files that one start hands to another | 1 MB, with their paths |
| Width of a menu | 80 letters, or the screen. What is longer ends with dots |

A text area has no limit, but `tt_text()` can only return one of up to 2 GB; for more it is
`TT_ERROR_FULL`. If there is no room for all that the user wants to paste, nothing
is pasted, and a message says so.

**Not there yet:** menus that scroll when they are higher than the screen; asking a table in which
order its rows are shown; other fonts than the bundled one except on
buttons and in text areas.

## 18. Trying a program

These variables in the environment help while you work on a program:

| | |
|---|---|
| `TT_BACKEND=x` or `TT_BACKEND=wayland` | takes this one, and no other. Without it, Wayland comes first where there is one |
| `TT_SCALE=1`, `2` or `3` | how many pixels a logical unit has |
| `TT_PRINT_HELPER=/path/twotone-print` | another program that talks to CUPS. With a path that does not exist, there are no printers, and a test cannot print anything by accident |
| `TT_COLOURS="amber on black"` | other colours. Try your program in white on black at least once |

Before you give your program to others: use it once with the keyboard alone, once in the
smallest size of its window, and once with `TT_SCALE=2`. With the keyboard:

| | |
|---|---|
| Tab, Shift+Tab, arrows | to the next part, or the one before |
| Space, Enter | presses, ticks, opens |
| Left, Right at the tabs | another page |
| Up in the first row of a table | to the headings. Left and Right go on, Enter sorts |
| Page Up, Page Down | scrolls |
| F10, Alt | the menus |
| Shift+F10, Menu | the context menu |
| Escape | closes what is open |
