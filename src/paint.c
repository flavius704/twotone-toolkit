#include "paint.h"
#include "look.h"

static const int corner[] = TTI_CORNER;
static const int inner_corner[] = TTI_INNER_CORNER;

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

/* Text in the middle of rect, cut to rect. Text that is too long starts at the
 * left edge, so that its beginning can be read. */
static void centred_text(tti_picture *picture, tti_rect rect, const tti_font *font,
                         const char *text, int colour)
{
    tti_rect before = picture->clip;
    int room = rect.width - text_width(font, text);

    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    tti_text(picture, font, rect.x + (room > 0 ? room / 2 : 0),
             rect.y + (rect.height - font->height) / 2, text, colour);
    picture->clip = before;
}

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state)
{
    int pressed = (state & TTI_PRESSED) != 0;
    int emergency = (state & TTI_EMERGENCY) != 0;
    int disabled = (state & TTI_DISABLED) != 0;
    /* A pressed emergency button turns white, as in the reference. */
    int inside = !disabled && pressed != emergency ? TTI_INK : TTI_PAPER;

    if (state & TTI_FOCUSED)
        tti_dotted_frame(picture, tti_rect_grown(rect, TTI_REACH), 0);
    if (disabled) {
        tti_dotted_frame(picture, rect, 1);
    } else {
        if (!pressed)
            tti_fill_round(picture, moved(rect, TTI_BUTTON_SHADOW), corner, TTI_CORNER_ROWS,
                           TTI_INK);
        tti_fill_round(picture, rect, corner, TTI_CORNER_ROWS, TTI_INK);
        tti_fill_round(picture, tti_rect_grown(rect, -TTI_BORDER), inner_corner,
                       TTI_INNER_CORNER_ROWS, inside);
    }
    centred_text(picture, tti_rect_grown(rect, -TTI_BORDER), font, text,
                 inside == TTI_INK ? TTI_PAPER : TTI_INK);
}

void tti_paint_display(tti_picture *picture, tti_rect rect, const char *text)
{
    tti_rect inside = tti_rect_grown(rect, -TTI_BORDER);
    tti_rect before = picture->clip;
    const tti_font *font = &tti_font_large;
    int room = rect.width - 2 * TTI_DISPLAY_PADDING;
    int right = rect.x + rect.width - TTI_DISPLAY_PADDING;
    int y;

    tti_fill(picture, rect, TTI_INK);
    tti_fill(picture, inside, TTI_PAPER);
    if (text_width(font, text) > room)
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
    tti_rect box = tti_title_close_box(rect);
    int colour = close_state & TTI_PRESSED ? TTI_PAPER : TTI_INK;
    int most = rect.width - 2 * box.width;
    int width = text_width(&tti_font_bold, title) + 2 * TTI_TITLE_PADDING;
    tti_rect plate;

    if (width > most)
        width = most;
    plate = (tti_rect){rect.x + (rect.width - width) / 2, rect.y, width, rect.height};

    tti_checker(picture, rect, TTI_CHECKER);
    tti_fill(picture, (tti_rect){rect.x, rect.y + rect.height, rect.width, TTI_BORDER}, TTI_INK);
    if (width > 2 * TTI_TITLE_PADDING) {
        tti_fill(picture, plate, TTI_INK);
        plate.x += TTI_BORDER;
        plate.width -= 2 * TTI_BORDER;
        tti_fill(picture, plate, TTI_PAPER);
        centred_text(picture, tti_rect_grown(plate, -TTI_BORDER), &tti_font_bold, title, TTI_INK);
    }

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
}

void tti_paint_menu_bar(tti_picture *picture, tti_rect rect)
{
    tti_fill(picture, rect, TTI_PAPER);
    tti_fill(picture, (tti_rect){rect.x, rect.y + rect.height, rect.width, TTI_BORDER}, TTI_INK);
}

void tti_paint_menu_title(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    int inside = state & TTI_PRESSED ? TTI_INK : TTI_PAPER;

    tti_fill(picture, rect, inside);
    centred_text(picture, rect, &tti_font_bold, text, inside == TTI_INK ? TTI_PAPER : TTI_INK);
}

void tti_paint_menu(tti_picture *picture, tti_rect rect)
{
    /* The two corners beside the shadow stay paper. X can only leave them out
     * with an extension, and menus lie on paper most of the time. */
    tti_rect box = {rect.x, rect.y, rect.width - TTI_WINDOW_SHADOW,
                    rect.height - TTI_WINDOW_SHADOW};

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
    int y = rect.y + (rect.height - tti_font_bold.height) / 2;

    tti_fill(picture, rect, inside);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, tti_rect_grown(rect, -TTI_BORDER), 0);
    tti_text(picture, &tti_font_bold, rect.x + TTI_MENU_PADDING, y, text, colour);
    tti_text(picture, &tti_font_normal,
             rect.x + rect.width - TTI_MENU_PADDING - text_width(&tti_font_normal, shortcut), y,
             shortcut, colour);
}
