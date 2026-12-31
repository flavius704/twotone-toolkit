/* Checkboxes, options, drop-down lists, sliders and progress bars. */
#include "look.h"
#include "paint.h"

/* How many units are missing at both sides of the first rows of a circle. */
static const int ring_outside[] = {11, 9, 7, 5, 4, 3, 3, 2, 1, 1, 1, 0, 0, 0, 0, 0};
static const int ring_inside[] = {10, 7, 6, 4, 3, 2, 2, 1, 1, 0, 0, 0, 0, 0};
static const int circle_outside[] = {8, 5, 4, 3, 2, 1, 1, 1, 0, 0, 0};
static const int circle_inside[] = {6, 4, 3, 2, 1, 1, 0, 0, 0};
static const int circle_dot[] = {3, 1, 1, 0, 0};

/* A circle of 2 * rows units around this middle. */
static void disc(tti_picture *picture, int x, int y, const int *insets, int rows, int colour)
{
    tti_fill_round(picture, (tti_rect){x - rows, y - rows, 2 * rows, 2 * rows}, insets, rows,
                   colour);
}

void tti_paint_ring(tti_picture *picture, tti_rect rect)
{
    tti_frame(picture, tti_rect_grown(rect, TTI_RING_GAP + TTI_FOCUS_LINE), TTI_FOCUS_LINE,
              TTI_INK);
}

void tti_paint_inner_ring(tti_picture *picture, tti_rect rect)
{
    tti_frame(picture, tti_rect_grown(rect, -TTI_FOCUS_GAP), TTI_FOCUS_LINE, TTI_INK);
}

void tti_paint_box(tti_picture *picture, tti_rect rect, int state)
{
    if (state & TTI_FOCUSED)
        tti_paint_ring(picture, rect);
    tti_fill(picture, rect, TTI_PAPER);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, rect, 0);
    else if (!(state & TTI_READ_ONLY))
        tti_frame(picture, rect, TTI_BORDER, TTI_INK);
}

static tti_rect check_box(tti_rect rect)
{
    return (tti_rect){rect.x, rect.y + (rect.height - TTI_CHECK_BOX) / 2, TTI_CHECK_BOX,
                      TTI_CHECK_BOX};
}

static void text_beside(tti_picture *picture, tti_rect rect, const char *text)
{
    rect.x += TTI_CHECK_BOX + TTI_CHECK_GAP;
    rect.width -= TTI_CHECK_BOX + TTI_CHECK_GAP;
    tti_paint_text(picture, rect, &tti_font_normal, text, TTI_AT_LEFT, TTI_INK);
}

void tti_paint_check(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    tti_rect box = check_box(tti_rect_sane(rect));
    tti_rect inside = tti_rect_grown(box, -TTI_BORDER);
    tti_rect before = picture->clip;

    tti_paint_box(picture, box, state);
    if (state & TTI_CHOSEN) {
        picture->clip = tti_rect_common(before, tti_picture_pixels(picture, inside));
        for (int i = 0; i < inside.width; i++) {
            tti_fill(picture, (tti_rect){inside.x + i - 2, inside.y + i, 5, 1}, TTI_INK);
            tti_fill(picture, (tti_rect){inside.x + inside.width - 3 - i, inside.y + i, 5, 1},
                     TTI_INK);
        }
        picture->clip = before;
    }
    text_beside(picture, rect, text);
}

static void dotted_circle(tti_picture *picture, int x, int y)
{
    /* The upper left corner of each dot, seen from the middle; one quarter. */
    static const int dots[][2] = {{-1, -11}, {3, -10}, {6, -8}, {8, -5}};

    for (int i = 0; i < 4; i++) {
        int right = dots[i][0];
        int up = dots[i][1];
        for (int turn = 0; turn < 4; turn++) {
            int next = -up - TTI_DOT;
            tti_fill(picture, (tti_rect){x + right, y + up, TTI_DOT, TTI_DOT}, TTI_INK);
            up = right;
            right = next;
        }
    }
}

void tti_paint_option(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    tti_rect box = check_box(tti_rect_sane(rect));
    int x = box.x + TTI_CHECK_BOX / 2;
    int y = box.y + TTI_CHECK_BOX / 2;

    if (state & TTI_FOCUSED) {
        disc(picture, x, y, ring_outside, 16, TTI_INK);
        disc(picture, x, y, ring_inside, 14, TTI_PAPER);
    }
    if (state & TTI_DISABLED) {
        dotted_circle(picture, x, y);
    } else {
        disc(picture, x, y, circle_outside, 11, TTI_INK);
        disc(picture, x, y, circle_inside, 9, TTI_PAPER);
    }
    if (state & TTI_CHOSEN)
        disc(picture, x, y, circle_dot, 5, TTI_INK);
    text_beside(picture, rect, text);
}

void tti_paint_dropdown(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    int disabled = (state & TTI_DISABLED) != 0;
    tti_rect end;
    tti_rect room;

    rect = tti_rect_sane(rect);
    end = (tti_rect){rect.x + rect.width - TTI_BORDER - TTI_FIELD_END, rect.y, TTI_FIELD_END,
                     rect.height};
    if (end.x < rect.x) {
        end.width -= rect.x - end.x;
        end.x = rect.x;
    }
    end = tti_rect_sane(end);
    tti_paint_box(picture, rect, state);
    if (disabled)
        tti_dotted_line(picture, end.x, rect.y + TTI_BORDER, rect.height - 2 * TTI_BORDER, 1);
    else
        tti_fill(picture, end, TTI_INK);
    tti_paint_arrow(picture, end, 1, disabled ? TTI_INK : TTI_PAPER);
    room = (tti_rect){rect.x + TTI_BORDER + TTI_FIELD_PADDING, rect.y,
                      end.x - rect.x - TTI_BORDER - 2 * TTI_FIELD_PADDING, rect.height};
    tti_paint_text(picture, room, &tti_font_normal, text, TTI_AT_LEFT, TTI_INK);
}

void tti_paint_row(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    tti_paint_choice(picture, rect, text, "", state);
}

void tti_paint_choice(tti_picture *picture, tti_rect rect, const char *text, const char *note,
                      int state)
{
    int note_width = tti_text_width(&tti_font_normal, note);
    int black = (state & TTI_PRESSED) && !(state & TTI_DISABLED);

    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, black ? TTI_INK : TTI_PAPER);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, tti_rect_grown(rect, -TTI_BORDER), 0);
    else if (state & TTI_CHOSEN && !black)
        tti_frame(picture, tti_rect_grown(rect, -1), TTI_BORDER, TTI_INK);
    if (black && (state & TTI_FOCUSED))
        tti_frame(picture, tti_rect_grown(rect, -TTI_FOCUS_GAP), 1, TTI_PAPER);
    if (state & TTI_WITH_LINE)
        tti_paint_menu_line(picture, rect);
    rect.x += TTI_MENU_PADDING;
    rect.width -= 2 * TTI_MENU_PADDING;
    rect = tti_rect_sane(rect);
    /* It never takes more than half of the room: the entry itself says more. */
    if (note_width > rect.width / 2)
        note_width = rect.width / 2;
    if (note_width > 0) {
        tti_rect end = {rect.x + rect.width - note_width, rect.y, note_width, rect.height};
        tti_paint_text(picture, end, &tti_font_normal, note, TTI_AT_RIGHT,
                       black ? TTI_PAPER : TTI_INK);
        rect.width -= note_width + TTI_MENU_PADDING;
    }
    tti_paint_text(picture, tti_rect_sane(rect), &tti_font_normal, text, TTI_AT_LEFT,
                   black ? TTI_PAPER : TTI_INK);
}

/* The triangle follows the text. At the right, both move to the left for it. */
void tti_paint_heading(tti_picture *picture, tti_rect rect, const char *text, int side,
                       int state)
{
    int is_sorted = state & (TTI_UPWARDS | TTI_DOWNWARDS);
    int extra = is_sorted ? TTI_ARROW_GAP + TTI_ARROW_WIDTH : 0;
    tti_rect room = tti_rect_sane(rect);
    int width = tti_text_width(&tti_font_bold, text);

    room.x += TTI_CELL_PADDING;
    room.width -= 2 * TTI_CELL_PADDING + extra;
    room.height -= TTI_BORDER;
    room = tti_rect_sane(room);
    width = width > room.width ? room.width : width;
    tti_paint_text(picture, room, &tti_font_bold, text, side, TTI_INK);
    if (side == TTI_AT_RIGHT)
        room.x += room.width - width;
    tti_fill(picture,
             (tti_rect){room.x, room.y + (room.height + tti_font_bold.height) / 2 +
                                    TTI_UNDERLINE - TTI_BORDER, width, 1}, TTI_INK);
    if (is_sorted)
        tti_paint_arrow(picture, (tti_rect){room.x + width + TTI_ARROW_GAP, room.y,
                                            TTI_ARROW_WIDTH, room.height},
                        (state & TTI_DOWNWARDS) != 0, TTI_INK);
}

void tti_paint_section(tti_picture *picture, tti_rect rect, const char *text, int has_line)
{
    tti_rect room = tti_rect_sane(rect);

    tti_fill(picture, room, TTI_PAPER);
    if (has_line)
        tti_fill(picture, (tti_rect){room.x, room.y, room.width, TTI_BORDER}, TTI_INK);
    room.x += TTI_MENU_PADDING - TTI_CELL_PADDING; /* above the texts of the rows */
    tti_paint_heading(picture, room, text, TTI_AT_LEFT, 0);
}

/* How far the handle can go. */
static int slider_way(tti_rect rect)
{
    return rect.width > TTI_SLIDER_HANDLE ? rect.width - TTI_SLIDER_HANDLE : 0;
}

tti_rect tti_slider_handle(tti_rect rect, tti_measure measure)
{
    int64_t range = (int64_t)measure.most - measure.least;
    int64_t done = (int64_t)measure.value - measure.least;

    rect = tti_rect_sane(rect);
    return (tti_rect){rect.x + (range > 0 ? (int)(slider_way(rect) * done / range) : 0),
                      rect.y + (rect.height - TTI_SLIDER_HANDLE_HEIGHT) / 2, TTI_SLIDER_HANDLE,
                      TTI_SLIDER_HANDLE_HEIGHT};
}

int tti_slider_value(tti_rect rect, tti_measure measure, int x)
{
    int64_t range = (int64_t)measure.most - measure.least;
    int way = slider_way(rect);
    int64_t at = (int64_t)x - rect.x - TTI_SLIDER_HANDLE / 2;

    if (way == 0 || at <= 0)
        return measure.least;
    if (at >= way)
        return measure.most;
    return (int)(measure.least + (at * range + way / 2) / way);
}

void tti_paint_slider(tti_picture *picture, tti_rect rect, tti_measure measure, int state)
{
    static const int corner[] = TTI_CORNER;
    static const int inner_corner[] = TTI_INNER_CORNER;
    tti_rect handle;
    tti_rect shadow;
    int middle;

    rect = tti_rect_sane(rect);
    handle = tti_slider_handle(rect, measure);
    middle = rect.y + (rect.height - TTI_BORDER) / 2;
    if (state & TTI_FOCUSED)
        tti_paint_ring(picture, rect);
    if (state & TTI_DISABLED) {
        tti_dotted_line(picture, rect.x, middle, rect.width, 0);
        tti_fill(picture, handle, TTI_PAPER);
        tti_dotted_frame(picture, handle, 1);
        return;
    }
    shadow = handle;
    shadow.x += TTI_BUTTON_SHADOW;
    shadow.y += TTI_BUTTON_SHADOW;
    tti_fill(picture, (tti_rect){rect.x, middle, rect.width, TTI_BORDER}, TTI_INK);
    if (!(state & TTI_PRESSED))
        tti_fill_round(picture, shadow, corner, TTI_CORNER_ROWS, TTI_INK);
    tti_fill_round(picture, handle, corner, TTI_CORNER_ROWS, TTI_INK);
    if (!(state & TTI_PRESSED))
        tti_fill_round(picture, tti_rect_grown(handle, -TTI_BORDER), inner_corner,
                       TTI_INNER_CORNER_ROWS, TTI_PAPER);
}

/* There is no clock in here: the block only moves when the program says that it did
 * some more. So it also shows when nothing goes on. */
static tti_rect moving_block(tti_rect room, int step)
{
    int width = room.width < 2 * TTI_PROGRESS_BLOCK ? room.width / 2 : TTI_PROGRESS_BLOCK;
    int way = room.width - width;
    int at = way > 0 ? (int)((int64_t)step * TTI_SCROLL_DOTS % (2 * way)) : 0;

    return (tti_rect){room.x + (at > way ? 2 * way - at : at), room.y, width, room.height};
}

tti_rect tti_progress_done(tti_rect rect, tti_measure measure, int step)
{
    tti_rect done = tti_rect_sane(tti_rect_grown(tti_rect_sane(rect), -TTI_BORDER));

    if (measure.value < 0)
        return moving_block(done, step);
    done.width = measure.most <= 0
                     ? 0 : (int)((int64_t)done.width * measure.value / measure.most);
    return done;
}

void tti_paint_progress(tti_picture *picture, tti_rect rect, tti_measure measure, int step)
{
    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, TTI_INK);
    tti_fill(picture, tti_rect_sane(tti_rect_grown(rect, -TTI_BORDER)), TTI_PAPER);
    tti_fill(picture, tti_progress_done(rect, measure, step), TTI_INK);
}
