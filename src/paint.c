#include "paint.h"
#include "look.h"
#include "twotone.h"

#include <string.h>

static const int corner[] = TTI_CORNER;
static const int inner_corner[] = TTI_INNER_CORNER;
static const int core_corner[] = TTI_CORE_CORNER;
static const int focus_corner[] = TTI_FOCUS_CORNER;
static const int focus_inner_corner[] = TTI_FOCUS_INNER_CORNER;

static tti_rect moved(tti_rect rect, int by)
{
    rect.x += by;
    rect.y += by;
    return rect;
}

void tti_paint_text(tti_picture *picture, tti_rect rect, const tti_font *font, const char *text,
                    int side, int colour)
{
    int bytes = (int)strlen(text);
    int is_cut = tti_text_width(font, text) > rect.width;
    int y = rect.y + (rect.height - font->height) / 2;
    int dots = is_cut ? tti_letter_width(font, 0x2026) : 0;
    tti_rect before = picture->clip;
    int width;
    int left = rect.x;

    if (dots > rect.width)
        return;
    if (is_cut)
        bytes = tti_fitting_bytes(font, text, rect.width - dots);
    width = tti_drawn_width(font, text, bytes, picture->scale);
    if (side == TTI_IN_MIDDLE)
        left += (rect.width - width - dots) / 2;
    else if (side == TTI_AT_RIGHT)
        left += rect.width - width - dots;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    tti_text_part(picture, font, left, y, text, bytes, colour);
    if (is_cut)
        tti_text(picture, font, left + width, y, "\xE2\x80\xA6", colour);
    picture->clip = before;
}

/* The gap is measured from the shadow, also when there is none at the moment:
 * the frame must not jump when the button is pressed. */
static void focus_frame(tti_picture *picture, tti_rect rect)
{
    rect.width += TTI_BUTTON_SHADOW;
    rect.height += TTI_BUTTON_SHADOW;
    tti_fill_round(picture, tti_rect_grown(rect, TTI_FOCUS_GAP + TTI_FOCUS_LINE), focus_corner,
                   TTI_FOCUS_CORNER_ROWS, TTI_INK);
    tti_fill_round(picture, tti_rect_grown(rect, TTI_FOCUS_GAP), focus_inner_corner,
                   TTI_FOCUS_INNER_CORNER_ROWS, TTI_PAPER);
}

/* A button without its text. Returns the colour for what is on it. */
static int empty_button(tti_picture *picture, tti_rect rect, int state)
{
    int pressed = (state & TTI_PRESSED) != 0;
    int stop = (state & TTI_STOP) != 0;
    int disabled = (state & TTI_DISABLED) != 0;
    /* A pressed stop button turns white, so that you see that the press arrived. */
    int inside = !disabled && pressed != stop ? TTI_INK : TTI_PAPER;

    if (state & TTI_FOCUSED)
        focus_frame(picture, rect);
    if (disabled) {
        tti_dotted_frame(picture, rect, 1);
    } else {
        if (!pressed)
            tti_fill_round(picture, moved(rect, TTI_BUTTON_SHADOW), corner, TTI_CORNER_ROWS,
                           TTI_INK);
        tti_fill_round(picture, rect, corner, TTI_CORNER_ROWS, TTI_INK);
        tti_fill_round(picture, tti_rect_grown(rect, -TTI_BORDER), inner_corner,
                       TTI_INNER_CORNER_ROWS, inside);
        /* A black button at rest must not look like a pressed one: a thin
         * white line runs inside its edge. */
        if (stop && !pressed) {
            tti_rect line = tti_rect_grown(rect, -TTI_BORDER);
            tti_fill_round(picture, line, inner_corner, TTI_INNER_CORNER_ROWS, TTI_PAPER);
            tti_fill_round(picture, tti_rect_grown(line, -TTI_STOP_LINE), core_corner,
                           TTI_CORE_CORNER_ROWS, TTI_INK);
        }
    }
    return inside == TTI_INK ? TTI_PAPER : TTI_INK;
}

static tti_rect inside_of_button(tti_rect rect, int state)
{
    rect = tti_rect_sane(tti_rect_grown(rect, -TTI_BORDER));
    if (state & TTI_STOP) /* keep off the white line */
        rect = tti_rect_sane(tti_rect_grown(rect, -2 * TTI_STOP_LINE));
    return rect;
}

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state)
{
    tti_rect room;
    int colour;

    rect = tti_rect_sane(rect);
    room = inside_of_button(rect, state);
    if (tti_text_width(font, text) > room.width || font->height > room.height)
        font = &tti_font_bold;
    colour = empty_button(picture, rect, state);
    tti_paint_text(picture, room, font, text, TTI_IN_MIDDLE, colour);
}

static int label_step(const tti_font *font, int centred)
{
    return font->height + (centred ? 0 : TTI_LABEL_LINE_GAP);
}

/* Of the widest line, if only those with a single long word may be wider than this. */
int tti_label_width(const tti_font *font, const char *text, int most)
{
    int widest = 0;

    while (text != NULL && widest < TTI_LABEL_WIDTH_MOST) {
        int bytes;
        const char *line = text;
        int width;
        text = tti_line(font, text, most, &bytes);
        width = tti_part_width(font, line, bytes);
        widest = width > widest ? width : widest;
    }
    return widest > TTI_LABEL_WIDTH_MOST ? TTI_LABEL_WIDTH_MOST : widest;
}

static int label_padding(int centred) { return centred ? TTI_ABOUT_PADDING : TTI_LABEL_PADDING; }

int tti_label_height(const tti_font *font, const char *text, int width, int centred)
{
    int height = 2 * label_padding(centred) - (label_step(font, centred) - font->height);
    int bytes;

    do {
        height += label_step(font, centred);
        text = tti_line(font, text, width, &bytes);
    } while (text != NULL && height < TTI_PICTURE_SIDE_MOST);
    return height;
}

static void draw_cut(tti_picture *picture, const tti_font *font, int x, int y, const char *text,
                     int room)
{
    int dots = tti_letter_width(font, 0x2026);
    int bytes = room > dots ? tti_fitting_bytes(font, text, room - dots) : 0;

    tti_text_part(picture, font, x, y, text, bytes, TTI_INK);
    tti_text(picture, font, x + tti_drawn_width(font, text, bytes, picture->scale), y,
             "\xE2\x80\xA6", TTI_INK);
}

void tti_paint_label(tti_picture *picture, tti_rect rect, const tti_font *font,
                     const char *text, int centred)
{
    tti_rect before = picture->clip;
    int y;

    rect = tti_rect_sane(rect);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    y = rect.y + label_padding(centred);
    while (text != NULL && y < rect.y + rect.height) {
        int bytes;
        const char *line = text;
        int x = rect.x;
        text = tti_line(font, text, rect.width, &bytes);
        while (bytes > 0 && line[bytes - 1] == ' ')
            bytes--;
        if (tti_part_width(font, line, bytes) > rect.width) {
            /* One word, too long even for its own line. Half a number without a sign
             * would look like another number. */
            draw_cut(picture, font, x, y, line, rect.width);
        } else {
            if (centred)
                x += (rect.width - tti_part_width(font, line, bytes)) / 2;
            tti_text_part(picture, font, x, y, line, bytes, TTI_INK);
        }
        y += label_step(font, centred);
    }
    picture->clip = before;
}

void tti_paint_line(tti_picture *picture, tti_rect rect)
{
    rect = tti_rect_sane(rect);
    rect.y += (rect.height - TTI_BORDER) / 2;
    rect.height = TTI_BORDER;
    tti_fill(picture, rect, TTI_INK);
}

void tti_paint_display(tti_picture *picture, tti_rect rect, const char *text)
{
    tti_rect before = picture->clip;
    const tti_font *font = &tti_font_large;
    tti_rect inside;
    int room;
    int right;
    int y;

    rect = tti_rect_sane(rect);
    inside = tti_rect_sane(tti_rect_grown(rect, -TTI_BORDER));
    room = rect.width - 2 * TTI_DISPLAY_PADDING;
    right = rect.x + rect.width - TTI_DISPLAY_PADDING;
    tti_fill(picture, rect, TTI_INK);
    if (inside.height < tti_font_bold.height)
        return; /* all black: rather no number than one without its point */
    tti_fill(picture, inside, TTI_PAPER);
    if (tti_text_width(font, text) > room || inside.height < font->height)
        font = &tti_font_bold;
    y = rect.y + (rect.height - font->height) / 2;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, inside));
    if (tti_text_width(font, text) > room) {
        /* A number without its first digits is a wrong number. If it is too
         * long even in small letters, a black block at the left says so. Only
         * whole letters are left beside it: half an 8 looks like a 3. */
        tti_rect block = {inside.x, inside.y, 2 * TTI_DISPLAY_PADDING, inside.height};
        int fitting = (right - block.x - block.width) / font->width;
        for (int extra = tti_text_length(text) - fitting; extra > 0; extra--)
            tti_next_character(&text);
        tti_fill(picture, block, TTI_INK);
        tti_text(picture, font, block.x + (block.width - font->width) / 2, y, "<", TTI_PAPER);
    }
    tti_text(picture, font, right - tti_text_width(font, text), y, text, TTI_INK);
    picture->clip = before;
}

tti_rect tti_title_close_box(tti_rect bar)
{
    return (tti_rect){bar.x, bar.y, bar.height + 2 * TTI_BORDER, bar.height};
}

int tti_title_width(const char *title)
{
    return tti_text_width(&tti_font_bold, title) + 2 * (TTI_TITLE_PADDING + TTI_BORDER);
}

/* The bar with the title in the middle, and as much free at both sides. */
static void bar_with_title(tti_picture *picture, tti_rect rect, const char *title, int side)
{
    int edges = 2 * (TTI_TITLE_PADDING + TTI_BORDER);
    int width = tti_title_width(title);
    int most = rect.width - 2 * side;
    tti_rect plate;

    if (width > most)
        width = most;
    plate = (tti_rect){rect.x + (rect.width - width) / 2, rect.y, width, rect.height};
    tti_checker(picture, rect, TTI_CHECKER);
    tti_fill(picture, (tti_rect){rect.x, rect.y + rect.height, rect.width, TTI_BORDER}, TTI_INK);
    if (width > edges) {
        tti_fill(picture, plate, TTI_INK);
        plate.x += TTI_BORDER;
        plate.width -= 2 * TTI_BORDER;
        tti_fill(picture, plate, TTI_PAPER);
        plate.x += TTI_TITLE_PADDING;
        plate.width -= 2 * TTI_TITLE_PADDING;
        tti_paint_text(picture, plate, &tti_font_bold, title, TTI_IN_MIDDLE, TTI_INK);
    }
}

static void draw_cross(tti_picture *picture, tti_rect box, int colour)
{
    for (int i = 0; i < 10; i++) {
        int x = box.x + (box.width - 12) / 2;
        int y = box.y + (box.height - 10) / 2 + i;
        tti_fill(picture, (tti_rect){x + i, y, 3, 1}, colour);
        tti_fill(picture, (tti_rect){x + 9 - i, y, 3, 1}, colour);
    }
}

void tti_paint_title_bar(tti_picture *picture, tti_rect rect, const char *title, int close_state)
{
    int colour = close_state & TTI_PRESSED ? TTI_PAPER : TTI_INK;
    tti_rect before = picture->clip;
    tti_rect box;

    rect = tti_rect_sane(rect);
    box = tti_title_close_box(rect);
    bar_with_title(picture, rect, title, box.width);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));

    /* The close box: a cross on a plate, at the left end. */
    tti_fill(picture, box, TTI_INK);
    box.width -= TTI_BORDER;
    tti_fill(picture, box, colour == TTI_INK ? TTI_PAPER : TTI_INK);
    draw_cross(picture, box, colour);
    picture->clip = before;
}

void tti_paint_menu_bar(tti_picture *picture, tti_rect rect)
{
    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, TTI_PAPER);
    tti_fill(picture, (tti_rect){rect.x, rect.y + rect.height, rect.width, TTI_BORDER}, TTI_INK);
}

void tti_paint_menu_title(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    int inside = state & TTI_PRESSED ? TTI_INK : TTI_PAPER;

    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, inside);
    tti_paint_text(picture, rect, &tti_font_bold, text, TTI_IN_MIDDLE,
                   inside == TTI_INK ? TTI_PAPER : TTI_INK);
}

void tti_paint_menu(tti_picture *picture, tti_rect rect)
{
    /* The two corners beside the shadow stay paper. X can only leave them out
     * with an extension, and menus lie on paper most of the time. */
    tti_rect box;

    rect = tti_rect_sane(rect);
    box = tti_rect_sane((tti_rect){rect.x, rect.y, rect.width - TTI_WINDOW_SHADOW,
                                   rect.height - TTI_WINDOW_SHADOW});
    tti_fill(picture, rect, TTI_PAPER);
    tti_fill(picture, moved(box, TTI_WINDOW_SHADOW), TTI_INK);
    tti_fill(picture, box, TTI_INK);
    tti_fill(picture, tti_rect_grown(box, -TTI_BORDER), TTI_PAPER);
}

void tti_paint_drawing(tti_picture *picture, int x, int y, const char *const *rows, int count,
                       int colour)
{
    for (int row = 0; row < count; row++)
        for (int column = 0; rows[row][column] != '\0'; column++)
            if (rows[row][column] == '#')
                tti_fill(picture, (tti_rect){x + column, y + row, 1, 1}, colour);
}

static void draw_tick(tti_picture *picture, int x, int y, int colour)
{
    static const char *const rows[TTI_TICK_HEIGHT] = {
        "...........#  ", "...........## ", "..........####", ".........#### ",
        "........####  ", "..#....####   ", ".###..####    ", "#########     ",
        ".#######      ", "..#####       ", "...####       ", "....##        "};

    tti_paint_drawing(picture, x, y, rows, TTI_TICK_HEIGHT, colour);
}

void tti_paint_menu_line(tti_picture *picture, tti_rect rect)
{
    rect = tti_rect_sane(rect);
    for (int x = 0; x < rect.width; x += 2 * TTI_BORDER)
        tti_fill(picture, tti_rect_common(rect, (tti_rect){rect.x + x, rect.y, TTI_BORDER,
                                                           TTI_BORDER}), TTI_INK);
}

void tti_paint_help(tti_picture *picture, tti_rect rect, const char *text, const char *notice)
{
    tti_rect black;

    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, TTI_PAPER);
    tti_fill(picture, (tti_rect){rect.x, rect.y, rect.width, TTI_BORDER}, TTI_INK);
    rect = tti_rect_sane((tti_rect){rect.x + TTI_MARGIN, rect.y + TTI_BORDER,
                                    rect.width - 2 * TTI_MARGIN, rect.height - TTI_BORDER});
    if (notice[0] != '\0') {
        /* It gets its room first, and the text what is left. */
        int width = tti_text_width(&tti_font_normal, notice);
        black = rect;
        black.width = width < rect.width ? width : rect.width;
        black.x += rect.width - black.width;
        rect = tti_rect_sane((tti_rect){rect.x, rect.y, black.x - TTI_MARGIN - TTI_GAP - rect.x,
                                        rect.height});
        /* Black up to the edge of the window. */
        tti_fill(picture, (tti_rect){black.x - TTI_MARGIN, black.y,
                                     black.width + 2 * TTI_MARGIN, black.height}, TTI_INK);
        tti_paint_text(picture, black, &tti_font_normal, notice, TTI_AT_LEFT, TTI_PAPER);
    }
    tti_paint_text(picture, rect, &tti_font_normal, text, TTI_AT_LEFT, TTI_INK);
}

void tti_paint_menu_entry(tti_picture *picture, tti_rect rect, const char *text,
                          const char *shortcut, int indent, int state)
{
    int inside = (state & TTI_PRESSED) && !(state & TTI_DISABLED) ? TTI_INK : TTI_PAPER;
    int colour = inside == TTI_INK ? TTI_PAPER : TTI_INK;
    int shortcut_width = tti_text_width(&tti_font_normal, shortcut);
    tti_rect room;

    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, inside);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, tti_rect_grown(rect, -TTI_BORDER), 0);
    if (state & TTI_CHOSEN)
        draw_tick(picture, rect.x + TTI_MENU_PADDING,
                  rect.y + (rect.height - TTI_TICK_HEIGHT) / 2, colour);
    room = tti_rect_sane((tti_rect){rect.x + TTI_MENU_PADDING + indent, rect.y,
                                    rect.width - 2 * TTI_MENU_PADDING - indent, rect.height});
    /* If there is no room for both, the text is cut and not the shortcut: half a shortcut
     * would be a wrong one. */
    if (shortcut_width > 0 && shortcut_width <= room.width) {
        tti_text(picture, &tti_font_normal, room.x + room.width - shortcut_width,
                 rect.y + (rect.height - tti_font_normal.height) / 2, shortcut, colour);
        room.width -= shortcut_width + TTI_MENU_PADDING;
        room = tti_rect_sane(room);
    }
    /* Exactly as wide as the letters that fit: the entries of a menu start
     * below each other, also when one of them is shortened. */
    if (tti_text_width(&tti_font_bold, text) < room.width)
        room.width = tti_text_width(&tti_font_bold, text);
    else
        room.width -= room.width % tti_font_bold.width;
    tti_paint_text(picture, room, &tti_font_bold, text, TTI_IN_MIDDLE, colour);
}

void tti_paint_ground(tti_picture *picture, tti_rect rect) { tti_dots(picture, rect, TTI_GROUND); }

void tti_paint_panel(tti_picture *picture, tti_rect rect, const char *title)
{
    tti_rect box;
    tti_rect before = picture->clip;

    rect = tti_rect_sane(rect);
    box = tti_rect_sane((tti_rect){rect.x, rect.y, rect.width - TTI_WINDOW_SHADOW,
                                   rect.height - TTI_WINDOW_SHADOW});
    tti_fill(picture, moved(box, TTI_WINDOW_SHADOW), TTI_INK);
    tti_fill(picture, box, TTI_INK);
    box = tti_rect_sane(tti_rect_grown(box, -TTI_BORDER));
    tti_fill(picture, box, TTI_PAPER);
    if (title[0] == '\0')
        return;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, box));
    box.height = TTI_TITLE_HEIGHT;
    bar_with_title(picture, box, title, 0);
    picture->clip = before;
}

/* Like a button without a shadow whose lower corners are missing. Tabs share the
 * line between them, so each one covers TTI_BORDER of the one before. */
void tti_paint_tab(tti_picture *picture, tti_rect rect, const char *text, int right, int state)
{
    int open = (state & TTI_OPEN) != 0;
    int is_lower = !open && !(state & TTI_DOCUMENT);
    int end;
    tti_rect before = picture->clip;
    tti_rect room;

    rect = tti_rect_sane(rect);
    end = rect.y + rect.height;
    if (is_lower) {
        rect.y += TTI_TAB_LOWER;
        rect.height -= TTI_TAB_LOWER;
    }
    room = rect;
    /* The open tab goes on through the line of the page. */
    rect.height += open ? TTI_BORDER : 0;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    rect.height += 2 * TTI_CORNER_ROWS; /* so that no lower corners are seen */
    if (state & TTI_DISABLED) {
        tti_fill(picture, rect, TTI_PAPER);
        tti_dotted_frame(picture, rect, 1);
    } else {
        tti_fill_round(picture, rect, corner, TTI_CORNER_ROWS, TTI_INK);
        tti_fill_round(picture, tti_rect_grown(rect, -TTI_BORDER), inner_corner,
                       TTI_INNER_CORNER_ROWS, TTI_PAPER);
    }
    if (is_lower)
        tti_fill(picture, (tti_rect){rect.x, end - TTI_BORDER, rect.width, TTI_BORDER}, TTI_INK);
    picture->clip = before;
    if (state & TTI_FOCUSED) /* outside there is no room for the frame */
        tti_frame(picture, tti_rect_grown(room, -TTI_BORDER - TTI_FOCUS_GAP), TTI_FOCUS_LINE,
                  TTI_INK);
    room = tti_rect_sane((tti_rect){room.x + TTI_BORDER, room.y,
                                    room.width - 2 * TTI_BORDER - (right - TTI_TAB_PADDING),
                                    room.height});
    if (right > TTI_TAB_PADDING && tti_text_width(&tti_font_bold, text) > room.width)
        room = tti_rect_sane((tti_rect){room.x + TTI_TAB_PADDING - TTI_BORDER, room.y,
                                        room.width - 2 * (TTI_TAB_PADDING - TTI_BORDER),
                                        room.height});
    tti_paint_text(picture, room, &tti_font_bold, text, TTI_IN_MIDDLE, TTI_INK);
}

/* A place in the row of tabs that can be pressed. Returns the colour for what is on it. */
static int tab_button(tti_picture *picture, tti_rect *rect, int is_pressed)
{
    enum { AROUND = 6 }; /* the lines of a tab stay */

    *rect = tti_rect_sane((tti_rect){rect->x + AROUND / 2, rect->y + AROUND,
                                     rect->width - AROUND, rect->height - 2 * AROUND});
    if (is_pressed)
        tti_fill(picture, *rect, TTI_INK);
    return is_pressed ? TTI_PAPER : TTI_INK;
}

void tti_paint_cross(tti_picture *picture, tti_rect rect, int is_pressed)
{
    int colour = tab_button(picture, &rect, is_pressed);

    draw_cross(picture, rect, colour);
}

void tti_paint_plus(tti_picture *picture, tti_rect rect, int is_pressed)
{
    int colour = tab_button(picture, &rect, is_pressed);
    int x = rect.x + rect.width / 2;
    int y = rect.y + rect.height / 2;

    tti_fill(picture, (tti_rect){x - 5, y - 1, 10, 2}, colour);
    tti_fill(picture, (tti_rect){x - 1, y - 5, 2, 10}, colour);
}

/* The way of the handle, between the arrows. */
static tti_rect scroll_way(tti_rect rect)
{
    int arrow = TTI_SCROLL_ARROW + TTI_BORDER;

    return (tti_rect){rect.x + TTI_BORDER, rect.y + arrow, rect.width - TTI_BORDER,
                      rect.height > 2 * arrow ? rect.height - 2 * arrow : 0};
}

/* A bar that lies is one that stands, with both directions exchanged. */
static tti_rect turned(tti_rect rect, int is_turned)
{
    return is_turned ? (tti_rect){rect.y, rect.x, rect.height, rect.width} : rect;
}

/* Of a bar that stands. */
static tti_rect handle_of(tti_rect rect, tti_scrolled scrolled)
{
    tti_rect way;
    int64_t hidden = scrolled.all - scrolled.seen;
    int height;

    way = scroll_way(tti_rect_sane(rect));
    way = tti_rect_sane((tti_rect){way.x + 3, way.y + 2, way.width - 6, way.height - 4});
    if (scrolled.all <= 0 || hidden <= 0)
        return way;
    height = (int)(way.height * (int64_t)scrolled.seen / scrolled.all);
    if (height < TTI_SCROLL_HANDLE_LEAST)
        height = TTI_SCROLL_HANDLE_LEAST;
    if (height > way.height)
        height = way.height;
    way.y += (int)((way.height - height) * scrolled.offset / hidden);
    way.height = height;
    return way;
}

tti_rect tti_scroll_handle(tti_rect rect, tti_scrolled scrolled)
{
    return turned(handle_of(turned(rect, scrolled.sideways), scrolled), scrolled.sideways);
}

int tti_scroll_bar_at(tti_rect rect, tti_scrolled scrolled, int x, int y)
{
    tti_rect way;
    tti_rect handle;

    if (!tti_rect_contains(rect, x, y))
        return TTI_NOWHERE;
    rect = turned(rect, scrolled.sideways);
    way = scroll_way(rect);
    handle = handle_of(rect, scrolled);
    y = scrolled.sideways ? x : y;
    if (y < way.y)
        return TTI_ARROW_UP;
    if (y >= way.y + way.height)
        return TTI_ARROW_DOWN;
    if (y < handle.y)
        return TTI_ABOVE;
    return y >= handle.y + handle.height ? TTI_BELOW : TTI_HANDLE;
}

/* box is that of a bar that stands. */
static void arrow_lines(tti_picture *picture, tti_rect box, int down, int colour, int sideways)
{
    static const int widths[] = {2, 6, 10, 12};
    int x = box.x + box.width / 2;
    int y = box.y + (box.height - 8) / 2;

    for (int i = 0; i < 4; i++) {
        int width = widths[down ? 3 - i : i];
        tti_rect line = {x - width / 2, y + 2 * i, width, 2};
        tti_fill(picture, turned(line, sideways), colour);
    }
}

void tti_paint_arrow(tti_picture *picture, tti_rect box, int down, int colour)
{
    arrow_lines(picture, box, down, colour, 0);
}

void tti_paint_tabs_arrow(tti_picture *picture, tti_rect rect, int is_left, int is_pressed,
                          int is_seen)
{
    int colour = tab_button(picture, &rect, is_pressed && is_seen);

    if (is_seen)
        arrow_lines(picture, (tti_rect){rect.y, rect.x, rect.height, rect.width}, !is_left,
                    colour, 1);
}

int tti_symbol_width(int symbol) { return symbol == TT_SYMBOL_FULLSCREEN ? 14 : 8; }

static void paint_symbol(tti_picture *picture, tti_rect box, int symbol, int colour)
{
    static const char *const corners[TTI_SYMBOL_HEIGHT] = {
        "#####    #####", "#####    #####", "##          ##", "##          ##",
        "##          ##", "",               "",               "##          ##",
        "##          ##", "##          ##", "#####    #####", "#####    #####"};

    if (symbol == TT_SYMBOL_FULLSCREEN)
        tti_paint_drawing(picture, box.x, box.y, corners, TTI_SYMBOL_HEIGHT, colour);
    else
        arrow_lines(picture, turned(box, 1), symbol == TT_SYMBOL_NEXT, colour, 1);
}

void tti_paint_symbol_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                             const char *text, int symbol, int is_after, int state)
{
    tti_rect room;
    tti_rect box = {0, 0, tti_symbol_width(symbol), TTI_SYMBOL_HEIGHT};
    int gap = text[0] != '\0' ? TTI_SYMBOL_GAP : 0;
    int colour;
    int64_t rest;

    rect = tti_rect_sane(rect);
    room = inside_of_button(rect, state);
    colour = empty_button(picture, rect, state);
    if (font->height > room.height)
        font = &tti_font_bold;
    rest = room.width - box.width - gap - tti_text_width(font, text);
    if (rest > 0) {
        room.x += (int)rest / 2;
        room.width -= (int)rest;
    }
    box.x = is_after ? room.x + room.width - box.width : room.x;
    box.y = room.y + (room.height - box.height) / 2;
    if (box.width <= room.width && box.height <= room.height)
        paint_symbol(picture, box, symbol, colour);
    room.x += is_after ? 0 : box.width + gap;
    room.width -= box.width + gap;
    tti_paint_text(picture, tti_rect_sane(room), font, text, TTI_AT_LEFT, colour);
}

void tti_paint_submenu(tti_picture *picture, tti_rect rect, const char *text, int indent,
                       int state)
{
    int is_inverted = (state & TTI_PRESSED) && !(state & TTI_DISABLED);
    tti_rect box = {rect.x + rect.width - TTI_MENU_PADDING - TTI_MENU_ARROW_ROOM / 2, rect.y,
                    TTI_MENU_ARROW_ROOM / 2, rect.height};
    tti_rect standing = {box.y, box.x, box.height, box.width};

    tti_paint_menu_entry(picture, rect, text, "", indent, state);
    tti_fill(picture, box, is_inverted ? TTI_INK : TTI_PAPER); /* a long text ends before it */
    arrow_lines(picture, standing, 1, is_inverted ? TTI_PAPER : TTI_INK, 1);
}

static void arrow(tti_picture *picture, tti_rect box, int down, int pressed, int sideways)
{
    tti_fill(picture, turned(box, sideways), pressed ? TTI_INK : TTI_PAPER);
    arrow_lines(picture, box, down, pressed ? TTI_PAPER : TTI_INK, sideways);
}

void tti_paint_scroll_bar(tti_picture *picture, tti_rect rect, tti_scrolled scrolled,
                          int pressed)
{
    tti_rect way;
    tti_rect box;
    tti_rect before = picture->clip;

    rect = tti_rect_sane(rect);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    tti_fill(picture, rect, TTI_INK); /* what remains of this are the lines */
    rect = turned(rect, scrolled.sideways);
    way = scroll_way(rect);
    box = (tti_rect){way.x, rect.y, way.width, TTI_SCROLL_ARROW};
    arrow(picture, box, 0, pressed == TTI_ARROW_UP, scrolled.sideways);
    box.y = rect.y + rect.height - TTI_SCROLL_ARROW;
    arrow(picture, box, 1, pressed == TTI_ARROW_DOWN, scrolled.sideways);
    if (way.height > 0) {
        tti_dots(picture, turned(way, scrolled.sideways), TTI_SCROLL_DOTS);
        tti_fill(picture, turned(handle_of(rect, scrolled), scrolled.sideways), TTI_INK);
    }
    picture->clip = before;
}
