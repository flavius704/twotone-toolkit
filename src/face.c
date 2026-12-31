#include "face.h"
#include "font.h"
#include "item.h"
#include "system_font.h"
#include "twotone.h"

#ifdef TWOTONE_TRUETYPE
#include "font_libraries.h"
#endif

#include <stdlib.h>
#include <string.h>

/* The bundled font stands on row 12 of 16. */
enum { BUNDLED_LINE = 16, BUNDLED_ASCENT = 12, BUNDLED_WIDTH = 8 };
enum { KNOWN = 1024 };

/* ---- What FreeType knows ---- */

#ifdef TWOTONE_TRUETYPE

static int open_system(tti_face *face)
{
    FT_Face system;
    int error = tti_open_face(face->name, &system);

    if (error != 0)
        return error;
    face->system = system;
    face->line = system->ascender - system->descender;
    face->ascent = system->ascender;
    face->em = system->units_per_EM;
    /* As in windows: a font that says its line is tiny would get gigantic letters. */
    return face->line <= 0 || face->em <= 0 || face->em > 4 * face->line ? TT_ERROR_SYSTEM : 0;
}

static void close_system(tti_face *face)
{
    if (face->system != NULL)
        tti_use.Done_Face(face->system);
}

static void look_up_system(const tti_face *face, tti_shape *shape)
{
    FT_UInt glyph = tti_use.Get_Char_Index(face->system, (FT_ULong)shape->code);
    FT_Fixed advance;

    if (glyph == 0 || glyph > INT32_MAX ||
        tti_use.Get_Advance(face->system, glyph, FT_LOAD_NO_SCALE, &advance) != 0 ||
        advance < 0 || advance > 8 * (FT_Fixed)face->line)
        return;
    shape->glyph = (int)glyph;
    shape->advance = (int)advance;
}

typedef struct {
    const tti_pen *pen;
    FT_Vector at;
} follower;

static int follow_move(const FT_Vector *to, void *given)
{
    follower *f = given;

    f->at = *to;
    f->pen->move(f->pen->to, 3 * to->x, 3 * to->y);
    return 0;
}

static int follow_line(const FT_Vector *to, void *given)
{
    follower *f = given;

    f->at = *to;
    f->pen->line(f->pen->to, 3 * to->x, 3 * to->y);
    return 0;
}

static int follow_conic(const FT_Vector *between, const FT_Vector *to, void *given)
{
    follower *f = given;

    f->pen->curve(f->pen->to, f->at.x + 2 * between->x, f->at.y + 2 * between->y,
                  to->x + 2 * between->x, to->y + 2 * between->y, 3 * to->x, 3 * to->y);
    f->at = *to;
    return 0;
}

static int follow_cubic(const FT_Vector *first, const FT_Vector *second, const FT_Vector *to,
                        void *given)
{
    follower *f = given;

    f->pen->curve(f->pen->to, 3 * first->x, 3 * first->y, 3 * second->x, 3 * second->y,
                  3 * to->x, 3 * to->y);
    f->at = *to;
    return 0;
}

static void draw_system(const tti_face *face, int glyph, const tti_pen *pen)
{
    static const FT_Outline_Funcs follow = {follow_move, follow_line, follow_conic, follow_cubic,
                                            0, 0};
    FT_Face system = face->system;
    follower f = {pen, {0, 0}};

    if (tti_use.Load_Glyph(system, (FT_UInt)glyph, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) == 0 &&
        system->glyph->format == FT_GLYPH_FORMAT_OUTLINE)
        tti_use.Outline_Decompose(&system->glyph->outline, &follow, &f);
}

int tti_face_table(const tti_face *face, const char *name, unsigned char **bytes, size_t *length)
{
    FT_ULong tag = FT_MAKE_TAG(name[0], name[1], name[2], name[3]);
    FT_ULong size = 0;

    *bytes = NULL;
    *length = 0;
    if (face->system == NULL ||
        tti_use.Load_Sfnt_Table(face->system, tag, 0, NULL, &size) != 0 || size == 0)
        return TT_ERROR_SYSTEM;
    *bytes = malloc(size);
    if (*bytes == NULL)
        return TT_ERROR_MEMORY;
    if (tti_use.Load_Sfnt_Table(face->system, tag, 0, *bytes, &size) != 0) {
        free(*bytes);
        *bytes = NULL;
        return TT_ERROR_SYSTEM;
    }
    *length = size;
    return 0;
}

static int has_table(const tti_face *face, const char *name)
{
    FT_ULong size = 0;

    return tti_use.Load_Sfnt_Table(face->system, FT_MAKE_TAG(name[0], name[1], name[2], name[3]), 0,
                                   NULL, &size) == 0 && size > 0;
}

int tti_face_is_embeddable(const tti_face *face)
{
    int marks;

    /* What fvar makes of a font is not in its file. */
    if (face->system == NULL || !has_table(face, "glyf") || has_table(face, "fvar"))
        return 0;
    marks = tti_use.Get_FSType_Flags(face->system);
    if (marks & (FT_FSTYPE_NO_SUBSETTING | FT_FSTYPE_BITMAP_EMBEDDING_ONLY))
        return 0;
    /* If there are several, the one that allows the most counts. */
    return !(marks & FT_FSTYPE_RESTRICTED_LICENSE_EMBEDDING) ||
           (marks & (FT_FSTYPE_PREVIEW_AND_PRINT_EMBEDDING | FT_FSTYPE_EDITABLE_EMBEDDING));
}

const char *tti_face_real_name(const tti_face *face)
{
    const char *name = face->system == NULL ? "Terminus"
                                            : tti_use.Get_Postscript_Name(face->system);

    return name == NULL ? "Font" : name;
}

#else

static int open_system(tti_face *face)
{
    (void)face;
    return TT_ERROR_NOT_SUPPORTED;
}

static void close_system(tti_face *face) { (void)face; }

static void look_up_system(const tti_face *face, tti_shape *shape)
{
    (void)face;
    (void)shape;
}

static void draw_system(const tti_face *face, int glyph, const tti_pen *pen)
{
    (void)face;
    (void)glyph;
    (void)pen;
}

int tti_face_table(const tti_face *face, const char *name, unsigned char **bytes, size_t *length)
{
    (void)face;
    (void)name;
    *bytes = NULL;
    *length = 0;
    return TT_ERROR_SYSTEM;
}

int tti_face_is_embeddable(const tti_face *face)
{
    (void)face;
    return 0;
}

const char *tti_face_real_name(const tti_face *face)
{
    (void)face;
    return "Terminus";
}

#endif

/* ---- All of them ---- */

static void free_face(tti_face *face)
{
    close_system(face);
    free(face->known);
    free(face->name);
    free(face);
}

static int new_face(const char *name, tti_face **face)
{
    tti_face *made = calloc(1, sizeof *made);
    int error = 0;

    if (made == NULL)
        return TT_ERROR_MEMORY;
    made->line = made->em = BUNDLED_LINE;
    made->ascent = BUNDLED_ASCENT;
    made->name = tti_text_copy(name);
    made->known = calloc(KNOWN, sizeof *made->known);
    if (made->name == NULL || made->known == NULL)
        error = TT_ERROR_MEMORY;
    else if (name[0] != '\0')
        error = open_system(made);
    if (error != 0)
        free_face(made);
    else
        *face = made;
    return error;
}

int tti_faces_find(tti_faces *faces, const char *name, int *number)
{
    int error;

    for (int i = 0; i < faces->count; i++) {
        if (strcmp(faces->all[i]->name, name) == 0) {
            *number = i;
            return 0;
        }
    }
    if (faces->count == TTI_FACES_MOST)
        return TT_ERROR_FULL;
    error = new_face(name, &faces->all[faces->count]);
    if (error == 0) {
        *number = faces->count++;
        return 0;
    }
    /* The same rule as in windows: this font or the bundled one. */
    if (strncmp(name, TTI_EXACT, strlen(TTI_EXACT)) != 0 ||
        (error != TT_ERROR_SYSTEM && error != TT_ERROR_NOT_SUPPORTED))
        return error;
    error = tti_faces_find(faces, "", number);
    return error == 0 ? 1 : error;
}

void tti_faces_free(tti_faces *faces)
{
    for (int i = 0; i < faces->count; i++)
        free_face(faces->all[i]);
    faces->count = 0;
}

static void look_up(const tti_face *face, tti_shape *shape)
{
    if (shape->code < 32 || shape->code == 127 || shape->code >= TTI_NO_LETTER)
        return;
    if (face->system != NULL) {
        look_up_system(face, shape);
    } else if (tti_font_letter(&tti_font_normal, shape->code) != NULL) {
        shape->glyph = (int)shape->code;
        shape->advance = tti_letter_width(&tti_font_normal, shape->code);
    }
}

tti_shape tti_face_shape(tti_face *face, int32_t code)
{
    tti_shape *place = &face->known[(uint32_t)code % KNOWN];

    if (place->code != code || code == 0) {
        *place = (tti_shape){code, 0, face->line / 2};
        look_up(face, place);
    }
    return *place;
}

/* A rectangle, counted from the top of the line. The other way round, it is a hole. */
static void draw_box(const tti_face *face, const tti_pen *pen, int x, int y, int width, int height,
                     int is_hole)
{
    long left = 3L * x;
    long right = 3L * (x + width);
    long top = 3L * (face->ascent - y);
    long bottom = 3L * (face->ascent - y - height);

    pen->move(pen->to, left, top);
    pen->line(pen->to, is_hole ? left : right, is_hole ? bottom : top);
    pen->line(pen->to, right, bottom);
    pen->line(pen->to, is_hole ? right : left, is_hole ? top : bottom);
}

/* The same box as in windows: the letter must be seen to be missing. */
static void draw_missing(const tti_face *face, const tti_pen *pen)
{
    int width = face->line / 2;
    int line = width / 8 > 0 ? width / 8 : 1;
    int top = face->line / 8;
    int height = face->line - face->line / 4;

    draw_box(face, pen, line, top, width - 2 * line, height, 0);
    draw_box(face, pen, 2 * line, top + line, width - 4 * line, height - 2 * line, 1);
}

/* Each run of pixels is a box. They are one shape, so no fine lines are seen between them. */
static void draw_bundled(const tti_face *face, tti_shape shape, const tti_pen *pen)
{
    const unsigned char *rows = tti_font_letter(&tti_font_normal, shape.code);
    int left = shape.advance - BUNDLED_WIDTH; /* an accent goes onto the letter before it */

    for (int row = 0; rows != NULL && row < BUNDLED_LINE; row++) {
        for (int column = 0; column < BUNDLED_WIDTH; column++) {
            int start = column;
            while (column < BUNDLED_WIDTH && (rows[row] >> column & 1))
                column++;
            if (column > start)
                draw_box(face, pen, left + start, row, column - start, 1, 0);
        }
    }
}

void tti_face_draw(tti_face *face, tti_shape shape, const tti_pen *pen)
{
    if (shape.glyph == 0)
        draw_missing(face, pen);
    else if (face->system == NULL)
        draw_bundled(face, shape, pen);
    else
        draw_system(face, shape.glyph, pen);
}
