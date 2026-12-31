/* Files larger than 2 GB on 32-bit systems. */
#define _FILE_OFFSET_BITS 64

#include "print.h"
#include "ask.h"
#include "drawing.h"
#include "event.h"
#include "item.h"
#include "pdf.h"
#include "print_memory.h"
#include "print_window.h"
#include "saving.h"
#include "system_font.h"
#include "window.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { UNITS_PER_INCH = 96, INCH = 25400 };
enum { USUAL_SIZE = 16 };
enum { WHITE = 0xFFFFFF };

enum {
    CHOOSING, /* the user looks at the window */
    MAKING,   /* the pages, one after another */
    SAVING,
    HANDING,  /* to the printer */
    OVER      /* the program is to be told */
};

/* What holds for the next text or line. */
typedef struct {
    int face, size;
    int32_t colour;
    int width, height; /* the units of the program; 0: the usual ones */
} style;

struct tti_print {
    int window; /* a handle */
    tti_print_window *choice;
    int question; /* a handle: where to save, or 0 */
    char *name;
    int flags;
    int is_colourful;

    tti_faces faces;
    tti_drawing drawing; /* the page that the program draws now */
    style base, now;     /* for the start of each page, and for this one */

    int is_told;       /* the program knows the paper */
    int width, height; /* and this is the room that it has on a page */
    int is_selection;  /* and only what is selected is to be printed */
    int count;         /* of pages */
    int asked;         /* the page that the program draws now, or 0 */
    int is_stale;      /* nobody wants that one any more */

    /* While the pages are made: */
    tti_sheets sheets;
    int place;    /* of the side of the paper that is made now: 0, 1 ... */
    int slot;     /* the place on it for the next page */
    int wanted;   /* the page that belongs there, or 0 */
    int has_side; /* it has begun in the PDF */
    int has_pages;

    int stage;
    FILE *file; /* for the PDF, or NULL */
    int no_file; /* why not: errno */
    tti_pdf *pdf;
    char *path;
    tti_saving *saving;
    int result;
    char *words;
};

/* ---- The end ---- */

static void stop_making(tti_print *print)
{
    print->wanted = print->asked = 0;
    tti_pdf_free(print->pdf);
    print->pdf = NULL;
    if (print->file != NULL)
        fclose(print->file);
    print->file = NULL;
}

/* words can be NULL. */
static void end(tti_print *print, int result, const char *words)
{
    stop_making(print);
    print->stage = OVER;
    print->result = result;
    if (result == 1)
        tti_print_window_done(print->choice);
    free(print->words);
    print->words = words == NULL ? NULL : tti_text_copy(words);
    if (print->words != NULL)
        tti_text_repair(print->words);
}

static void end_with_error(tti_print *print, int error, int system_error)
{
    end(print, error, error == TT_ERROR_SYSTEM && system_error != 0 ? strerror(system_error)
                                                                    : tt_error_text(error));
}

const char *tti_print_words(const tti_print *print)
{
    return print->words == NULL ? "" : print->words;
}

/* ---- The pages ---- */

/* A file without a name, which is gone when it is closed. */
static FILE *open_unnamed(void)
{
    const char *folder = getenv("TMPDIR");
    char name[1000];
    FILE *file;
    int fd;

    if (folder == NULL || folder[0] != '/' || strlen(folder) > sizeof name - 40)
        folder = "/tmp";
    snprintf(name, sizeof name, "%s/twotone-print-XXXXXX", folder);
    fd = mkstemp(name);
    if (fd < 0)
        return NULL;
    unlink(name);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    file = fdopen(fd, "w+b");
    if (file == NULL)
        close(fd);
    return file;
}

static void want(tti_print *print, int page)
{
    char text[100];

    print->wanted = page;
    if (print->count > 0)
        snprintf(text, sizeof text, "Making page %d of %d", page, print->count);
    else
        snprintf(text, sizeof text, "Making page %d", page);
    tti_print_window_say(print->choice, text);
}

static void go_to_next(tti_print *print);

static void start_making(tti_print *print)
{
    if (!tti_print_window_prepare(print->choice))
        return;
    if (print->file == NULL) {
        end_with_error(print, TT_ERROR_SYSTEM, print->no_file);
        return;
    }
    print->pdf = tti_pdf_new(print->file, &print->faces);
    if (print->pdf == NULL) {
        end_with_error(print, TT_ERROR_MEMORY, 0);
        return;
    }
    print->stage = MAKING;
    print->sheets = *tti_print_window_sheets(print->choice);
    /* Nobody can begin with the last page before he knows which one that is. */
    if (print->count == TTI_PRINT_NOT_KNOWN)
        print->sheets.is_reversed = 0;
    print->place = print->slot = print->has_side = 0;
    print->is_stale = 1; /* it was for the preview */
    go_to_next(print);
}

static void save(tti_print *print)
{
    int system_error;
    int error = tti_saving_start(&print->saving, fileno(print->file), print->path, &system_error);

    stop_making(print);
    if (error != 0) {
        end_with_error(print, error, system_error);
        return;
    }
    print->stage = SAVING;
    tti_print_window_say(print->choice, "Saving the file");
}

static void hand_over(tti_print *print)
{
    int error;

    rewind(print->file); /* it is read by somebody else */
    error = tti_print_window_hand_over(print->choice);

    if (error != 0) {
        end_with_error(print, error, 0);
        return;
    }
    print->stage = HANDING;
    tti_print_window_say(print->choice, "Handing it over to the printer");
}

static void finish_making(tti_print *print)
{
    int system_error;
    int error;

    if (!print->has_pages) { /* a PDF file without a page is none */
        end(print, TT_ERROR_VALUE, "There is no page to print");
        return;
    }
    tti_pdf_finish(print->pdf, print->name);
    error = tti_pdf_error(print->pdf, &system_error);
    if (error != 0) {
        end_with_error(print, error, system_error);
        return;
    }
    if (tti_print_window_is_file(print->choice))
        save(print);
    else
        hand_over(print);
}

static void begin_side(tti_print *print)
{
    int width, height;

    tti_sheets_side_size(&print->sheets, &width, &height);
    tti_pdf_page(print->pdf, width, height);
    /* CUPS cuts off what is wider than the paper. In a file, nobody wants to read it lying. */
    if (tti_sheets_is_wide(&print->sheets) && !tti_print_window_is_file(print->choice))
        tti_pdf_across(print->pdf);
    if (print->sheets.is_upside_down)
        tti_pdf_turn(print->pdf);
    print->has_side = 1;
}

static void end_side(tti_print *print)
{
    if (print->has_side)
        tti_pdf_page_end(print->pdf);
    print->has_side = print->slot = 0;
    print->place++;
}

/* From here on. Sides on which nothing stands are made on the way. */
static void go_to_next(tti_print *print)
{
    const tti_sheets *sheets = &print->sheets;
    int sides = print->count < 0 ? INT_MAX : tti_sheets_sides(sheets, print->count);
    int page = 0;

    while (page == 0 && print->place < tti_sheets_places(sheets, sides)) {
        int side = tti_sheets_side_at(sheets, sides, print->place);
        if (side > INT_MAX / TTI_A_SIDE_MOST - 1) {
            end_with_error(print, TT_ERROR_FULL, 0);
            return;
        }
        if (side < 0)
            begin_side(print);
        else if (print->slot < sheets->a_side)
            page = tti_sheets_page(sheets, print->count, side * sheets->a_side + print->slot);
        if (page == 0 && side >= 0 && print->slot == 0)
            break; /* nobody knew that these were all */
        if (page == 0)
            end_side(print);
    }
    if (page != 0)
        want(print, page);
    else
        finish_making(print);
}

static void add_page(tti_print *print)
{
    tti_placed placed = tti_sheets_place(&print->sheets, print->slot);

    if (!print->has_side)
        begin_side(print);
    tti_pdf_draw(print->pdf, &print->drawing, &placed);
    if (print->sheets.has_frames) {
        tti_placed whole = tti_sheets_whole(&print->sheets);
        tti_drawing frame = {0};
        tti_sheets_add_frame(&print->sheets, print->slot, &frame);
        tti_pdf_draw(print->pdf, &frame, &whole);
        tti_drawing_free(&frame);
    }
    print->has_pages = 1;
}

/* The program has drawn the page that was wanted. If it did not know how many there are, it may
 * have found out just now that this one does not exist. */
static void take_page(tti_print *print)
{
    int system_error;
    int error;

    if (print->count < 0 || print->wanted <= print->count)
        add_page(print);
    print->wanted = 0;
    print->slot++;
    error = tti_pdf_error(print->pdf, &system_error);
    if (error != 0)
        end_with_error(print, error, system_error);
    else
        go_to_next(print);
}

static void tell(tti_print *print, int type, int value)
{
    tt_event event = {.type = type, .window = print->window, .item = tti_print_dialog(print),
                      .value = value, .age = -1};

    tti_event_add(&event);
}

static void look_at_saving(tti_print *print)
{
    int system_error;
    int state = tti_saving_state(print->saving, &system_error);

    if (state == 1)
        return;
    tti_saving_stop(print->saving);
    print->saving = NULL;
    if (state == 0)
        end(print, 1, print->path);
    else
        end_with_error(print, state, system_error);
}

/* The program has to count its pages again if they get another size, or if there are others. */
static void look_at_paper(tti_print *print)
{
    int is_selection = tti_print_window_wants_selection(print->choice);
    int width, height;

    if (!tti_print_window_knows_paper(print->choice) || print->stage != CHOOSING)
        return;
    tti_sheets_area(tti_print_window_sheets(print->choice), &width, &height);
    if (width == print->width && height == print->height && is_selection == print->is_selection)
        return;
    print->width = width;
    print->height = height;
    print->is_selection = is_selection;
    print->is_told = 0;
    print->is_stale = 1;
    print->count = TTI_PRINT_NOT_SAID;
    tti_print_window_count(print->choice, print->count, 0);
}

/* Where the ending begins, as in "notes.txt", or the end of the name. "Dr. Smith" and "2024.12"
 * have none. */
static char *ending_of(char *name)
{
    enum { MOST = 5 };
    static const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char digits[] = "0123456789";
    char *point = strrchr(name, '.');
    size_t length = point == NULL ? 0 : strlen(point + 1);

    if (length == 0 || length > MOST || strpbrk(point + 1, letters) == NULL)
        return name + strlen(name);
    for (const char *c = point + 1; *c != '\0'; c++)
        if (strchr(letters, *c) == NULL && strchr(digits, *c) == NULL)
            return name + strlen(name);
    return point;
}

/* "notes.txt" becomes "notes.pdf". */
static void ask_where(tti_print *print)
{
    char name[TTI_TITLE_MOST + 10];
    const char *start = print->name + strspn(print->name, "."); /* no hidden file */

    snprintf(name, sizeof name - 4, "%s", start);
    for (char *c = name; *c != '\0'; c++)
        if (*c == '/' || *c == '\n')
            *c = '-';
    *ending_of(name) = '\0';
    if (name[0] == '\0')
        snprintf(name, sizeof name - 4, "Document");
    memcpy(name + strlen(name), ".pdf", 5);
    print->question = tt_ask_file(tti_print_dialog(print), TT_FILE_SAVE, "Save as PDF file", name,
                                  "PDF files (*.pdf)\nAll files (*)");
    if (print->question < 0) {
        end_with_error(print, print->question, 0);
        print->question = 0;
    }
}

static void go_if_wanted(tti_print *print)
{
    if (print->stage != CHOOSING || print->question != 0 ||
        !tti_print_window_must_go(print->choice))
        return;
    if (tti_print_window_is_file(print->choice))
        ask_where(print);
    else
        start_making(print);
}

static void look_at_printers(tti_print *print)
{
    int news = tti_print_window_news(print->choice);

    if (news == TTI_PRINT_HANDED)
        end(print, 1, tti_print_window_words(print->choice));
    else if (news == TTI_PRINT_FAILED)
        end(print, TT_ERROR_SYSTEM, tti_print_window_words(print->choice));
    look_at_paper(print);
    go_if_wanted(print);
}

static void ask_for_page(tti_print *print, int page)
{
    print->asked = page;
    print->is_stale = 0;
    print->now = print->base;
    tti_drawing_clear(&print->drawing);
    if (print->base.width > 0)
        tti_drawing_add(&print->drawing, &(tti_drawn){.what = TTI_DRAWN_UNITS,
                                                      .numbers = {print->base.width,
                                                                  print->base.height}});
    tell(print, TT_EVENT_PAGE, page);
}

int tti_print_go_on(tti_print *print)
{
    int page;

    if (print->stage == SAVING)
        look_at_saving(print);
    if (print->stage != OVER)
        look_at_printers(print);
    if (print->stage == OVER) {
        tell(print, TT_EVENT_PRINTED, print->result);
        return 1;
    }
    /* One after another: the program finishes its page first, also if nobody wants it now. */
    if (print->asked != 0)
        return 0;
    if (!print->is_told) {
        print->is_told = 1;
        tell(print, TT_EVENT_PAPER, 0);
        return 1;
    }
    page = print->stage == CHOOSING ? tti_preview_page(tti_print_window_preview(print->choice))
                                    : print->wanted;
    if (page != 0)
        ask_for_page(print, page);
    return page != 0;
}

/* ---- The window ---- */

int tti_print_dialog(const tti_print *print) { return tti_print_window_dialog(print->choice); }

int tti_print_question(const tti_print *print) { return print->question; }

int tti_print_open(tti_print **made, int window, const char *name, int flags)
{
    tti_print *print = calloc(1, sizeof *print);
    int error;

    if (print == NULL)
        return TT_ERROR_MEMORY;
    print->window = window;
    print->flags = flags;
    print->count = TTI_PRINT_NOT_SAID;
    print->base.size = USUAL_SIZE;
    print->now = print->base;
    print->name = tti_text_copy(name);
    print->file = open_unnamed();
    print->no_file = errno;
    /* The bundled font is number 0, which is what a page has that sets no other. */
    if (print->name == NULL || tti_faces_find(&print->faces, "", &print->base.face) != 0)
        error = TT_ERROR_MEMORY;
    else
        error = tti_print_window_open(&print->choice, window, name,
                                      (flags & TT_PRINT_SELECTION) != 0,
                                      print->file == NULL ? -1 : fileno(print->file));
    if (error != 0) {
        tti_print_free(print);
        return error;
    }
    tti_sheets_area(tti_print_window_sheets(print->choice), &print->width, &print->height);
    print->is_colourful = tti_windows[tti_window_find(tti_print_dialog(print))].colours ==
                          TT_COLOURS_FULL;
    *made = print;
    return 0;
}

void tti_print_free(tti_print *print)
{
    stop_making(print);
    if (print->saving != NULL)
        tti_saving_stop(print->saving);
    tti_drawing_free(&print->drawing);
    tti_faces_free(&print->faces);
    free(print->name);
    free(print->path);
    free(print->words);
    if (print->choice != NULL)
        tti_print_window_free(print->choice);
    free(print);
}

void tti_print_stop(void)
{
    tti_saving_wait();
    tti_memory_forget();
}

static void take_path(tti_print *print, int is_chosen)
{
    int length = is_chosen ? tt_answer(print->question, NULL, 0) : -1;
    char *path = length < 0 ? NULL : malloc((size_t)length + 1);

    if (path != NULL) {
        tt_answer(print->question, path, length + 1);
        free(print->path);
        print->path = path;
        start_making(print);
    } else if (is_chosen) {
        end_with_error(print, TT_ERROR_MEMORY, 0);
    }
    print->question = 0;
}

static void cancel(tti_print *print)
{
    /* Too late if the file is there already: then it is not cancelled, but done. The same if the
     * printer has said just now that it has the pages. */
    if (print->saving != NULL && !tti_saving_cancel(print->saving))
        return;
    print->saving = NULL;
    if (print->stage == HANDING)
        look_at_printers(print);
    if (print->stage != OVER)
        end(print, 0, NULL); /* the helper takes back what it has sent */
}

void tti_print_event(tti_print *print, const tt_event *event)
{
    int what = TTI_PRINT_NOTHING;

    if (print->stage == OVER)
        return;
    if (event->type == TT_EVENT_ANSWER)
        take_path(print, event->value);
    else
        what = tti_print_window_event(print->choice, event,
                                      print->stage == CHOOSING && print->question == 0);
    if (what == TTI_PRINT_CANCEL)
        cancel(print);
    else
        look_at_paper(print); /* the user may have chosen another */
    if (what != TTI_PRINT_CANCEL)
        go_if_wanted(print);
}

/* ---- What a program calls ---- */

int tt_print(int window, const char *name, int flags)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(name, TTI_TITLE_MOST) || (flags & ~TT_PRINT_SELECTION) != 0)
        return TT_ERROR_VALUE;
    return tti_ask_print(window, name, flags);
}

/* The usual units: as large on paper as they are in a window, more or less. */
static int usual_units(int length) { return (int)tti_ratio(length, UNITS_PER_INCH, INCH); }

int tt_paper(int job, tt_paper_info *info)
{
    const tti_print *print = tti_ask_find_print(job);

    if (print == NULL)
        return TT_ERROR_HANDLE;
    if (info == NULL)
        return TT_ERROR_VALUE;
    memset(info, 0, sizeof *info);
    info->width = usual_units(print->width);
    info->height = usual_units(print->height);
    info->real_width = print->width;
    info->real_height = print->height;
    info->selection = print->is_selection;
    return 0;
}

int tt_set_pages(int job, int count, int current)
{
    tti_print *print = tti_ask_find_print(job);

    if (print == NULL)
        return TT_ERROR_HANDLE;
    if (count < -1 || current < 0 || (count >= 0 && current > count))
        return TT_ERROR_VALUE;
    print->count = count;
    tti_print_window_count(print->choice, count, current);
    return 0;
}

/* The one whose page is being drawn. */
static int find_page(int job, tti_print **print)
{
    *print = tti_ask_find_print(job);
    return *print == NULL ? TT_ERROR_HANDLE : (*print)->asked != 0 ? 0 : TT_ERROR_VALUE;
}

int tt_page_done(int job)
{
    tti_print *print;
    tti_print_preview *preview;
    int error = find_page(job, &print);
    int page;

    if (error != 0)
        return error;
    page = print->asked;
    print->asked = 0;
    print->now = print->base;
    preview = tti_print_window_preview(print->choice);
    if (print->is_stale)
        return 0;
    if (print->stage == MAKING)
        take_page(print);
    else if (print->stage == CHOOSING && page == tti_preview_page(preview))
        tti_preview_take(preview, &print->drawing, &print->faces);
    return 0;
}

/* What is set between two pages holds for all that follow. */
static void set_style(tti_print *print, const style *new_style)
{
    print->now = *new_style;
    if (print->asked == 0)
        print->base = *new_style;
}

int tt_draw_area(int job, int width, int height)
{
    tti_print *print = tti_ask_find_print(job);
    style changed;

    if (print == NULL)
        return TT_ERROR_HANDLE;
    if (width < 0 || height < 0 || (width == 0) != (height == 0))
        return TT_ERROR_VALUE;
    changed = print->now;
    changed.width = width;
    changed.height = height;
    set_style(print, &changed);
    if (print->asked == 0)
        return 0;
    tti_drawing_add(&print->drawing,
                    &(tti_drawn){.what = TTI_DRAWN_UNITS, .numbers = {width, height}});
    return print->drawing.is_failed ? TT_ERROR_MEMORY : 0;
}

int tt_draw_font(int job, const char *name, int size)
{
    tti_print *print = tti_ask_find_print(job);
    style changed;
    int result;

    if (print == NULL)
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(name, TTI_TITLE_MOST) || size < 1 || size > TTI_DRAWN_SIZE_MOST)
        return TT_ERROR_VALUE;
    changed = print->now;
    result = tti_faces_find(&print->faces, name, &changed.face);
    if (result < 0)
        return result;
    changed.size = size;
    set_style(print, &changed);
    return result;
}

int tt_draw_colour(int job, int colour)
{
    tti_print *print = tti_ask_find_print(job);
    style changed;

    if (print == NULL)
        return TT_ERROR_HANDLE;
    if (colour < 0 || colour > WHITE)
        return TT_ERROR_VALUE;
    if (!print->is_colourful && colour != 0 && colour != WHITE)
        return TT_ERROR_COLOURS;
    changed = print->now;
    changed.colour = colour;
    set_style(print, &changed);
    return 0;
}

/* length is the most that is taken, or -1. The 0 at the end of the text always ends it, so a
 * program cannot make us read what is behind it. Returns the real length, or an error. */
static int text_length(const char *text, int length)
{
    size_t most = length < 0 || length > TTI_DRAWN_TEXT_MOST ? TTI_DRAWN_TEXT_MOST + 1
                                                             : (size_t)length;

    if (text == NULL || length < -1)
        return TT_ERROR_VALUE;
    most = strnlen(text, most);
    return most > TTI_DRAWN_TEXT_MOST ? TT_ERROR_VALUE : (int)most;
}

int tt_draw_width(int job, const char *text, int length)
{
    tti_print *print = tti_ask_find_print(job);

    if (print == NULL)
        return TT_ERROR_HANDLE;
    length = text_length(text, length);
    if (length < 0)
        return length;
    return tti_walk_width(print->faces.all[print->now.face], print->now.size, text, length);
}

int tt_draw_fitting(int job, const char *text, int length, int width)
{
    tti_print *print = tti_ask_find_print(job);

    if (print == NULL)
        return TT_ERROR_HANDLE;
    length = text_length(text, length);
    if (length < 0 || width < 0)
        return TT_ERROR_VALUE;
    return tti_walk_fitting(print->faces.all[print->now.face], print->now.size, text, length,
                            width);
}

static int add(tti_print *print, const tti_drawn *drawn)
{
    tti_drawing_add(&print->drawing, drawn);
    return print->drawing.is_failed ? TT_ERROR_MEMORY : 0;
}

int tt_draw_text(int job, int x, int y, const char *text, int length)
{
    tti_print *print;
    int error = find_page(job, &print);

    if (error != 0)
        return error;
    length = text_length(text, length);
    if (length < 0)
        return length;
    return add(print, &(tti_drawn){.what = TTI_DRAWN_TEXT,
                                   .numbers = {print->now.face, print->now.size,
                                               print->now.colour, x, y},
                                   .length = length,
                                   .bytes = (const unsigned char *)text});
}

int tt_draw_line(int job, int x1, int y1, int x2, int y2, int width)
{
    tti_print *print;
    int error = find_page(job, &print);

    if (error != 0)
        return error;
    if (width < 0)
        return TT_ERROR_VALUE;
    return add(print, &(tti_drawn){.what = TTI_DRAWN_LINE,
                                   .numbers = {x1, y1, x2, y2, width, print->now.colour}});
}

int tt_draw_box(int job, int x, int y, int width, int height, int line)
{
    tti_print *print;
    int error = find_page(job, &print);

    if (error != 0)
        return error;
    if (width < 0 || height < 0 || line < TT_DRAW_FILLED)
        return TT_ERROR_VALUE;
    return add(print, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                   .numbers = {x, y, width, height, line, print->now.colour}});
}

static void copy_colours(unsigned char *to, const unsigned char *row, int width)
{
    for (int i = 0; i < width; i++) {
        uint32_t pixel;
        memcpy(&pixel, row + 4 * (size_t)i, sizeof pixel);
        *to++ = (unsigned char)(pixel >> 16);
        *to++ = (unsigned char)(pixel >> 8);
        *to++ = (unsigned char)pixel;
    }
}

int tt_draw_picture(int job, int x, int y, int width, int height, int format, int pixels_wide,
                    int pixels_high, int stride, const void *pixels)
{
    tti_print *print;
    int error = find_page(job, &print);
    int is_rgb = format == TT_PICTURE_RGB;
    int64_t row = is_rgb ? 3 * (int64_t)pixels_wide : ((int64_t)pixels_wide + 7) / 8;
    unsigned char *to;

    if (error != 0)
        return error;
    if (width < 0 || height < 0 || pixels == NULL || format < TT_PICTURE_BITS ||
        format > TT_PICTURE_PHOTO || pixels_wide < 1 || pixels_high < 1 ||
        pixels_wide > TTI_PICTURE_SIDE_MOST || pixels_high > TTI_PICTURE_SIDE_MOST ||
        stride < (is_rgb ? 4 * (int64_t)pixels_wide : row))
        return TT_ERROR_VALUE;
    if (is_rgb && !print->is_colourful)
        return TT_ERROR_COLOURS;
    to = tti_drawing_add_room(
        &print->drawing,
        &(tti_drawn){.what = TTI_DRAWN_PICTURE,
                     .numbers = {x, y, width, height, pixels_wide, pixels_high,
                                 is_rgb                       ? -1
                                 : format == TT_PICTURE_PHOTO ? 0 /* the darker one is black */
                                                              : print->now.colour},
                     .length = row * pixels_high});
    if (to == NULL)
        return TT_ERROR_MEMORY;
    for (int i = 0; i < pixels_high; i++) {
        const unsigned char *from = (const unsigned char *)pixels + (size_t)i * (size_t)stride;
        if (is_rgb)
            copy_colours(to, from, pixels_wide);
        else
            memcpy(to, from, (size_t)row);
        to += row;
    }
    return 0;
}
