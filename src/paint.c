#include "paint.h"
#include "look.h"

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

static int text_width(const tti_font *font, const char *text)
{
    /* Far more than any window: longer text is cut anyway. */
    int length = tti_text_length(text);

    return (length > TTI_PICTURE_SIDE_MOST ? TTI_PICTURE_SIDE_MOST : length) * font->width;
}

/* Whole letters in the middle of rect. If they do not all fit, three dots say
 * so: "100" cut to "10" would be another button. */
static void centred_text(tti_picture *picture, tti_rect rect, const tti_font *font,
                         const char *text, int colour)
{
    int width = text_width(font, text);
    int y = rect.y + (rect.height - font->height) / 2;
    int fitting = rect.width / font->width;
    tti_rect before = picture->clip;

    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    if (width <= rect.width) {
        tti_text(picture, font, rect.x + (rect.width - width) / 2, y, text, colour);
    } else if (fitting > 0) {
        /* What is left over goes to both sides. */
        int left = rect.x + (rect.width - fitting * font->width) / 2;
        tti_rect letters = {left, rect.y, (fitting - 1) * font->width, rect.height};
        tti_text(picture, font, left + letters.width, y, "\xE2\x80\xA6", colour);
        picture->clip = tti_rect_common(picture->clip, tti_picture_pixels(picture, letters));
        tti_text(picture, font, left, y, text, colour);
    }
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

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state)
{
    int pressed = (state & TTI_PRESSED) != 0;
    int emergency = (state & TTI_EMERGENCY) != 0;
    int disabled = (state & TTI_DISABLED) != 0;
    /* A pressed emergency button turns white, as in the reference. */
    int inside = !disabled && pressed != emergency ? TTI_INK : TTI_PAPER;
    tti_rect room;

    rect = tti_rect_sane(rect);
    room = tti_rect_sane(tti_rect_grown(rect, -TTI_BORDER));
    if (emergency) /* keep off the white line */
        room = tti_rect_sane(tti_rect_grown(room, -2 * TTI_EMERGENCY_LINE));
    if (text_width(font, text) > room.width || font->height > room.height)
        font = &tti_font_bold;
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
        if (emergency && !pressed) {
            tti_rect line = tti_rect_grown(rect, -TTI_BORDER);
            tti_fill_round(picture, line, inner_corner, TTI_INNER_CORNER_ROWS, TTI_PAPER);
            tti_fill_round(picture, tti_rect_grown(line, -TTI_EMERGENCY_LINE), core_corner,
                           TTI_CORE_CORNER_ROWS, TTI_INK);
        }
    }
    centred_text(picture, room, font, text,
                 inside == TTI_INK ? TTI_PAPER : TTI_INK);
}

void tti_paint_label(tti_picture *picture, tti_rect rect, const tti_font *font, const char *text)
{
    char line[TTI_LABEL_WIDTH_MOST / 8 * 4 + 5]; /* a character has at most 4 bytes */

    rect = tti_rect_sane(rect);
    rect.y += TTI_LABEL_PADDING;
    rect.height = font->height;
    while (*text != '\0') {
        size_t length = 0;
        while (text[length] != '\0' && text[length] != '\n' && length < sizeof line - 1) {
            line[length] = text[length];
            length++;
        }
        line[length] = '\0';
        centred_text(picture, rect, font, line, TTI_INK);
        rect.y += font->height;
        /* What did not fit into the line would be cut anyway. */
        while (*text != '\0' && *text != '\n')
            text++;
        if (*text == '\n')
            text++;
    }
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
    if (text_width(font, text) > room || inside.height < font->height)
        font = &tti_font_bold;
    y = rect.y + (rect.height - font->height) / 2;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, inside));
    if (text_width(font, text) > room) {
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
    tti_text(picture, font, right - text_width(font, text), y, text, TTI_INK);
    picture->clip = before;
}

tti_rect tti_title_close_box(tti_rect bar)
{
    return (tti_rect){bar.x, bar.y, bar.height + 2 * TTI_BORDER, bar.height};
}

void tti_paint_title_bar(tti_picture *picture, tti_rect rect, const char *title, int close_state)
{
    int colour = close_state & TTI_PRESSED ? TTI_PAPER : TTI_INK;
    int edges = 2 * (TTI_TITLE_PADDING + TTI_BORDER);
    int width = text_width(&tti_font_bold, title) + edges;
    tti_rect before = picture->clip;
    tti_rect box;
    tti_rect plate;
    int most;

    rect = tti_rect_sane(rect);
    box = tti_title_close_box(rect);
    most = rect.width - 2 * box.width;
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
        centred_text(picture, plate, &tti_font_bold, title, TTI_INK);
    }
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));

    /* The close box: a cross on a plate, at the left end. */
    tti_fill(picture, box, TTI_INK);
    box.width -= TTI_BORDER;
    tti_fill(picture, box, colour == TTI_INK ? TTI_PAPER : TTI_INK);
    for (int i = 0; i < 10; i++) {
        int x = box.x + (box.width - 12) / 2;
        int y = box.y + (box.height - 10) / 2 + i;
        tti_fill(picture, (tti_rect){x + i, y, 3, 1}, colour);
        tti_fill(picture, (tti_rect){x + 9 - i, y, 3, 1}, colour);
    }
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
    centred_text(picture, rect, &tti_font_bold, text, inside == TTI_INK ? TTI_PAPER : TTI_INK);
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

void tti_paint_menu_entry(tti_picture *picture, tti_rect rect, const char *text,
                          const char *shortcut, int state)
{
    int inside = (state & TTI_PRESSED) && !(state & TTI_DISABLED) ? TTI_INK : TTI_PAPER;
    int colour = inside == TTI_INK ? TTI_PAPER : TTI_INK;
    int shortcut_width = text_width(&tti_font_normal, shortcut);
    tti_rect room;

    rect = tti_rect_sane(rect);
    tti_fill(picture, rect, inside);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, tti_rect_grown(rect, -TTI_BORDER), 0);
    room = tti_rect_sane((tti_rect){rect.x + TTI_MENU_PADDING, rect.y,
                                    rect.width - 2 * TTI_MENU_PADDING, rect.height});
    /* If there is no room for both, the text is more important. */
    if (shortcut_width > 0 &&
        text_width(&tti_font_bold, text) + TTI_MENU_PADDING + shortcut_width <= room.width)
        tti_text(picture, &tti_font_normal, room.x + room.width - shortcut_width,
                 rect.y + (rect.height - tti_font_normal.height) / 2, shortcut, colour);
    /* Exactly as wide as the letters that fit: the entries of a menu start
     * below each other, also when one of them is shortened. */
    if (text_width(&tti_font_bold, text) < room.width)
        room.width = text_width(&tti_font_bold, text);
    else
        room.width -= room.width % tti_font_bold.width;
    centred_text(picture, room, &tti_font_bold, text, colour);
}
