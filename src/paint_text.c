/* Text fields, number fields and text areas. */
#include "look.h"
#include "paint.h"

/* Of fields. A text area can have another one. */
static const tti_font *const field_font = &tti_font_normal;

/* ---- One line ---- */

static int advance_of(const tti_font *font, int32_t code, int secret)
{
    if (secret)
        return TTI_SECRET_STEP;
    return code == '\t' ? TTI_TAB_LETTERS * tti_letter_width(font, ' ')
                        : tti_letter_width(font, code);
}

/* Without the limit that labels have: the cursor stands after a text of any length. An int is
 * enough for a row of an area, which is never longer than TTI_VIEW_MOST. */
int tti_edited_width(const tti_font *font, const char *text, int length, int secret)
{
    const char *end = text + length;
    int is_even = font->width > 0 && !secret;
    int width = 0;

    while (text < end) {
        int plain = is_even ? tti_plain_letters(text, end) : 0;
        width += plain * font->width;
        text += plain;
        /* At least one, or a letter with an accent would be looked at again for ever. */
        do
            width += text < end ? advance_of(font, tti_next_within(&text, end), secret) : 0;
        while (text < end && (!is_even || *text != ' '));
    }
    return width;
}

int tti_edited_place(const tti_font *font, const char *text, int length, int secret, int x)
{
    const char *at = text;
    int width = 0;

    while (at < text + length) {
        const char *next = at;
        int advance = advance_of(font, tti_next_within(&next, text + length), secret);
        if (x < width + (advance + 1) / 2)
            break;
        width += advance;
        at = next;
    }
    return (int)(at - text);
}

/* Most texts have many more plain letters than others, and a large one is measured in
 * front of the user. So they have a short way here. */
int tti_edited_row(const tti_font *font, const char *text, int length, int start, int room,
                   int *next)
{
    int plain = tti_letter_width(font, 'x');
    int after_space = -1;
    int width = 0;
    int at = start;

    while (at < length) {
        const char *here = text + at;
        int32_t code = (unsigned char)*here;
        int before = at;
        if (code > ' ' && code < 0x7F) {
            width += plain;
            at++;
        } else if (code == '\n' || (code == '\r' && at + 1 < length && here[1] == '\n')) {
            *next = at + 1 + (code == '\r');
            return at - start;
        } else {
            code = tti_next_within(&here, text + length);
            width += advance_of(font, code, 0);
            at = (int)(here - text);
            if (code == ' ') {
                after_space = at;
                continue;
            }
        }
        if (width > room && room > 0 && before > start) {
            *next = after_space >= 0 ? after_space : before;
            return *next - start;
        }
    }
    *next = -1;
    return length - start;
}

static void secret_dot(tti_picture *picture, int x, int y, int colour)
{
    static const int insets[] = {2, 1, 0, 0};

    x += (TTI_SECRET_STEP - TTI_SECRET_DOT) / 2;
    tti_fill_round(picture, (tti_rect){x, y, TTI_SECRET_DOT, TTI_SECRET_DOT}, insets,
                   TTI_SECRET_DOT / 2, colour);
}

/* Letters without tabs are drawn together. */
static void letters(tti_picture *picture, tti_rect rect, int x, const tti_edited *line, int colour)
{
    const tti_font *font = line->font;
    const char *at = line->text;
    const char *end = line->text + line->length;
    int y = rect.y + (rect.height - font->height) / 2;

    while (at < end && x < rect.x + rect.width) {
        const char *next = at;
        int width = 0;
        if (line->secret) {
            tti_next_within(&next, end);
            secret_dot(picture, x, rect.y + (rect.height - TTI_SECRET_DOT) / 2, colour);
            width = TTI_SECRET_STEP;
        } else if (*at == '\t') {
            next++;
            width = advance_of(font, '\t', 0);
        } else {
            while (next < end && *next != '\t' && x + width < rect.x + rect.width)
                width += advance_of(font, tti_next_within(&next, end), 0);
            if (x + width > rect.x)
                tti_text_part(picture, font, x, y, at, (int)(next - at), colour);
        }
        x += width;
        at = next;
    }
}

void tti_paint_edited(tti_picture *picture, tti_rect rect, int x, const tti_edited *line)
{
    tti_rect before = picture->clip;
    int marked = line->font->height + TTI_SELECTION_HEIGHT - field_font->height;
    tti_rect mark = {0, 0, 0, marked < rect.height ? marked : rect.height};

    rect = tti_rect_sane(rect);
    mark.y = rect.y + (rect.height - mark.height) / 2;
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    letters(picture, rect, x, line, TTI_INK);
    if (line->from < line->to) {
        tti_rect clip = picture->clip;
        mark.x = x + tti_edited_width(line->font, line->text, line->from, line->secret);
        mark.width = tti_edited_width(line->font, line->text + line->from, line->to - line->from,
                                      line->secret);
        picture->clip = tti_rect_common(clip, tti_picture_pixels(picture, mark));
        tti_fill(picture, mark, TTI_INK);
        letters(picture, rect, x, line, TTI_PAPER);
        picture->clip = clip;
    }
    if (line->cursor >= 0) {
        mark.x = x + tti_edited_width(line->font, line->text, line->cursor, line->secret);
        mark.width = TTI_CARET;
        tti_fill(picture, mark, TTI_INK);
    }
    picture->clip = before;
}

/* ---- Fields ---- */

tti_rect tti_field_room(tti_rect rect, int cut, int state)
{
    int left = TTI_BORDER + TTI_FIELD_PADDING;
    int right = left;

    if (cut & TTI_CUT_LEFT)
        left = TTI_BORDER + TTI_CUT_WIDTH + TTI_CUT_GAP;
    if (cut & TTI_CUT_RIGHT)
        right = TTI_BORDER + TTI_CUT_WIDTH + TTI_CUT_GAP;
    if (state & TTI_WRONG)
        right += TTI_FIELD_END;
    if (state & TTI_WITH_EYE)
        right += TTI_FIELD_END;
    rect.x += left;
    rect.width -= left + right;
    return tti_rect_sane(rect);
}

static void black_sign(tti_picture *picture, tti_rect rect, const tti_font *sign_font,
                       const char *sign)
{
    tti_fill(picture, rect, TTI_INK);
    tti_text(picture, sign_font, rect.x + (rect.width - sign_font->width) / 2,
             rect.y + (rect.height - sign_font->height) / 2, sign, TTI_PAPER);
}

void tti_paint_sign(tti_picture *picture, tti_rect rect, const char *sign)
{
    black_sign(picture, tti_rect_sane(rect), &tti_font_large, sign);
}

/* Black as the end of a drop-down list, since it can be pressed. White while the password
 * is seen. */
static void eye(tti_picture *picture, tti_rect rect, int state)
{
    static const char *const rows[TTI_EYE_HEIGHT] = {
        ".......#######.......", ".....###.....###.....", "...###..#####..###...",
        "..##...#######...##..", ".##....#######....##.", "##.....#######.....##",
        ".##....#######....##.", "..##...#######...##..", "...###..#####..###...",
        ".....###.....###.....", ".......#######......."};
    int is_black = !(state & (TTI_DISABLED | TTI_REVEALED));

    if (is_black)
        tti_fill(picture, rect, TTI_INK);
    else if (state & TTI_DISABLED)
        tti_dotted_line(picture, rect.x, rect.y, rect.height, 1);
    else
        tti_fill(picture, (tti_rect){rect.x, rect.y, TTI_BORDER, rect.height}, TTI_INK);
    tti_paint_drawing(picture, rect.x + (rect.width - TTI_EYE_WIDTH) / 2,
                      rect.y + (rect.height - TTI_EYE_HEIGHT) / 2, rows, TTI_EYE_HEIGHT,
                      is_black ? TTI_PAPER : TTI_INK);
}

void tti_paint_field(tti_picture *picture, tti_rect rect, int cut, int state)
{
    tti_rect before = picture->clip;
    tti_rect inside;
    int right;

    rect = tti_rect_sane(rect);
    inside = tti_rect_sane(tti_rect_grown(rect, -TTI_BORDER));
    right = inside.x + inside.width;
    tti_paint_box(picture, rect, state);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    if (state & TTI_WITH_EYE) {
        right -= TTI_FIELD_END;
        eye(picture, (tti_rect){right, inside.y, TTI_FIELD_END, inside.height}, state);
        if (state & TTI_WRONG) /* two black squares would look like one */
            tti_fill(picture, (tti_rect){right, inside.y, TTI_BORDER, inside.height}, TTI_PAPER);
    }
    if (state & TTI_WRONG) {
        right -= TTI_FIELD_END;
        black_sign(picture, (tti_rect){right, inside.y, TTI_FIELD_END, inside.height},
                   &tti_font_large, "!");
    }
    if (cut & TTI_CUT_LEFT)
        black_sign(picture, (tti_rect){inside.x, inside.y, TTI_CUT_WIDTH, inside.height},
                   field_font, "<");
    if (cut & TTI_CUT_RIGHT)
        black_sign(picture,
                   (tti_rect){right - TTI_CUT_WIDTH, inside.y, TTI_CUT_WIDTH, inside.height},
                   field_font, ">");
    picture->clip = before;
}

void tti_paint_small_button(tti_picture *picture, tti_rect rect, const char *text, int state)
{
    tti_paint_button(picture, rect, &tti_font_bold, text,
                     state & (TTI_PRESSED | TTI_DISABLED));
}
