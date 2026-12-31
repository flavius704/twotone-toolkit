#include "colours.h"
#include "carrier.h"
#include "image.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "places.h"
#include "window.h"

#include <stdlib.h>
#include <string.h>

/* ---- The scheme ---- */

static const tti_pair black_on_white = {0x000000, 0xFFFFFF};
tti_pair tti_scheme;

static int digit(char sign)
{
    if (sign >= '0' && sign <= '9')
        return sign - '0';
    if (sign >= 'a' && sign <= 'f')
        return sign - 'a' + 10;
    return sign >= 'A' && sign <= 'F' ? sign - 'A' + 10 : -1;
}

/* A name, or # and six digits. Returns what comes after it, or NULL. */
static const char *read_colour(const char *text, uint32_t *colour)
{
    static const struct {
        const char *name;
        uint32_t colour;
    } names[] = {{"black", 0x000000}, {"white", 0xFFFFFF}, {"green", 0x33FF33},
                 {"amber", 0xFFB000}};
    size_t length;

    text += strspn(text, " \t");
    length = strcspn(text, " \t\r\n");
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        if (strlen(names[i].name) == length && strncmp(text, names[i].name, length) == 0) {
            *colour = names[i].colour;
            return text + length;
        }
    }
    if (text[0] != '#' || length != 7)
        return NULL;
    *colour = 0;
    for (int i = 1; i < 7; i++) {
        if (digit(text[i]) < 0)
            return NULL;
        *colour = *colour << 4 | (uint32_t)digit(text[i]);
    }
    return text + length;
}

int tti_pair_read(const char *text, tti_pair *pair)
{
    tti_pair read;

    text = read_colour(text, &read.ink);
    if (text == NULL)
        return 0;
    text += strspn(text, " \t");
    if (strncmp(text, "on", 2) != 0 || (text[2] != ' ' && text[2] != '\t'))
        return 0;
    text = read_colour(text + 2, &read.paper);
    if (text == NULL)
        return 0;
    text += strspn(text, " \t\r");
    /* With the same colour twice, nothing could be read any more. */
    if ((*text != '\0' && *text != '\n') || read.ink == read.paper)
        return 0;
    *pair = read;
    return 1;
}

/* One place for all programs: later, the Compositor or the Manager writes there. Until
 * then it is the first line of a small file, or TT_COLOURS for a single program.
 *
 * This waits for the disk with the user's folder. A thread would not help: a window has to
 * have its colours before it is shown. With TT_COLOURS, the file is left alone. */
void tti_scheme_read(void)
{
    const char *wish = getenv("TT_COLOURS");
    char *home;
    char *file;
    char *text;

    tti_scheme = black_on_white;
    if (wish != NULL && tti_pair_read(wish, &tti_scheme))
        return;
    home = tti_home();
    file = home == NULL ? NULL : tti_config_file(home, "/twotone/colours");
    text = file == NULL ? NULL : tti_read_file(file);
    if (text != NULL)
        tti_pair_read(text, &tti_scheme);
    free(text);
    free(file);
    free(home);
}

/* How bright it seems to people, from 0 to 255,000. */
static uint32_t brightness(uint32_t colour)
{
    return 299 * (colour >> 16 & 0xFF) + 587 * (colour >> 8 & 0xFF) + 114 * (colour & 0xFF);
}

int tti_scheme_is_light(void)
{
    return brightness(tti_scheme.ink) > brightness(tti_scheme.paper);
}

/* ---- Parts with colours of their own ---- */

/* The inside of a button has round corners: row by row at both ends, and the rest at once.
 * A picture has up to TTI_IMAGE_PIECES, which are fewer. Everything else is one piece. */
enum { CORNER_ROWS = TTI_INNER_CORNER_ROWS, PIECES = 2 * CORNER_ROWS + 1 };

static tti_rect piece_of_button(tti_rect inside, int piece)
{
    static const int insets[] = TTI_INNER_CORNER;
    int row = piece < CORNER_ROWS ? piece : PIECES - 1 - piece; /* from the nearer end */

    if (inside.height < 2 * CORNER_ROWS) /* then it is drawn without */
        return piece == CORNER_ROWS ? inside : (tti_rect){0, 0, 0, 0};
    if (piece == CORNER_ROWS)
        return (tti_rect){inside.x, inside.y + CORNER_ROWS, inside.width,
                          inside.height - 2 * CORNER_ROWS};
    return (tti_rect){inside.x + insets[row],
                      piece < CORNER_ROWS ? inside.y + row : inside.y + inside.height - 1 - row,
                      inside.width - 2 * insets[row], 1};
}

/* A piece of what lies inside the frame. The frame itself and the shadow belong to the
 * scheme, and so does what lies around them. */
static tti_rect piece_of(const tti_item *item, int piece)
{
    static const tti_rect nothing = {0, 0, 0, 0};
    tti_rect inside = tti_rect_sane(tti_rect_grown(item->rect, -TTI_BORDER));

    if (item->kind == TTI_BUTTON)
        return piece_of_button(inside, piece);
    if (piece > 0)
        return nothing;
    switch (item->kind) {
    case TTI_LABEL: return item->rect; /* it has no frame */
    case TTI_AREA:
    case TTI_LOG:
    case TTI_LIST:
    case TTI_TABLE: return tti_layout_body(item); /* without the scroll bar */
    case TTI_PROGRESS: /* what is not done yet is paper */
        return tti_progress_done(item->rect, (tti_measure){0, item->most, item->value},
                                 item->block);
    default: return inside;
    }
}

/* Where the picture is drawn the other way round at rest, background and text change places:
 * a red stop button shall be red then. What is done of a progress bar is only ink. */
static tti_pair pair_of(const tti_item *item)
{
    int is_turned = item->stop || item->kind == TTI_PROGRESS;

    return is_turned ? (tti_pair){item->colours.paper, item->colours.ink} : item->colours;
}

/* A disabled part gives them up. And a progress bar that is like the paper of the user would
 * show nothing at all: then ink is better. */
static int shows_own_colours(const tti_item *item)
{
    return item->has_colours && !item->disabled &&
           !(item->kind == TTI_PROGRESS && item->colours.paper == tti_scheme.paper);
}

int tti_window_coloured(int window, int after, tti_rect part, tti_coloured *coloured)
{
    const tti_window *w = &tti_windows[window];
    int i = after < 0 ? w->item : after / PIECES;
    int piece = after < 0 ? PIECES : after % PIECES + 1;

    if (w->coloured == 0)
        return -1;
    for (;; piece++) {
        const tti_item *item;
        tti_rect seen;
        if (piece >= PIECES) {
            i = tti_item_after_open(i);
            piece = 0;
        }
        if (i < 0)
            return -1;
        item = &tti_items[i];
        if (item->image != NULL && item->image->pixels != NULL) {
            if (piece < TTI_IMAGE_PIECES && tti_image_seen(item, piece, part, coloured))
                return i * PIECES + piece;
        } else if (shows_own_colours(item)) {
            seen = tti_rect_common(piece_of(item, piece), item->view);
            seen = tti_rect_common(tti_picture_pixels(&w->picture, seen), part);
            coloured->rect = seen;
            coloured->pixels = NULL;
            coloured->pair = pair_of(item);
            if (seen.width > 0 && seen.height > 0)
                return i * PIECES + piece;
        } else {
            piece = PIECES - 1; /* nothing here: the next item */
        }
    }
}
