/* Choosing a font. It has a few fonts of its own: copies of some that this system has, so that
 * a file can be damaged or go away. Ends with 77 if there are none, or no fontconfig. */
#include "field.h"
#include "redraw.h"
#include "system_font.h"
#include "user.h"

#include <dirent.h>
#include <poll.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char place[] = "/tmp/twotone-fonts-XXXXXX";
static char original[3][1000]; /* where the system has them */
static char same_width[600], bold[600], other[600]; /* exact names */
static char system_family[200];         /* of the first two */
static int window, button;

static int part(int dialog, int kind, int number)
{
    for (int i = tti_item_find(dialog); i >= 0; i = tti_item_after(i))
        if (tti_items[i].kind == kind && number-- == 0)
            return tti_item_handle(i);
    return 0;
}

enum { SEARCH, STYLE, SIZE }; /* the fields and the lists, from the left */
enum { USUAL, CANCEL, CONFIRM };

static int field(int question, int which) { return part(question, TTI_FIELD, which); }
static int list(int question, int which) { return part(question, TTI_LIST, which); }

static int value(int item)
{
    int result = -100;

    CHECK(tt_value(item, &result) == 0);
    return result;
}

static int has(int item, const char *text)
{
    char buffer[2000] = "";

    if (tt_text(item, buffer, sizeof buffer) >= 0 && strcmp(buffer, text) == 0)
        return 1;
    fprintf(stderr, "\"%s\" and not \"%s\"\n", buffer, text);
    return 0;
}

/* The text of the row that is chosen, or "". */
static const char *chosen(int question, int which)
{
    static char text[1000];

    text[0] = '\0';
    if (value(list(question, which)) >= 0)
        tt_cell(list(question, which), value(list(question, which)), 0, text, sizeof text);
    return text;
}

/* fontconfig looks for new fonts at most once a second. It compares the dates of the folders in
 * whole seconds, so it does not see a change in the second of its last look. */
static void let_a_second_pass(void) { poll(NULL, 0, 1100); }

/* Is the family of this font in the list? */
static int has_row(int question, const char *name)
{
    char text[1000];

    for (int i = 1; i < tt_count(list(question, 0)); i++)
        if (tt_cell(list(question, 0), i, 0, text, sizeof text) > 0 &&
            strncmp(name + 6, text, strlen(text)) == 0 && name[6 + strlen(text)] == ':')
            return 1;
    return 0;
}

static int is_enabled(int item) { return !tti_items[tti_item_find(item)].disabled; }

static void click(int item)
{
    settle();
    point(TTI_PRESS, item);
    point(TTI_RELEASE, item);
    settle();
}

static void write_into(int question, int which, const char *text)
{
    tt_set_focus(field(question, which));
    key(question, 'a', TT_CTRL);
    key(question, TT_KEY_DELETE, 0);
    while (*text != '\0')
        key(question, tti_next_character(&text), 0);
    settle();
}

/* Presses Enter. The answer, or -1 if there is none. */
static int answer(int question, char *name, int size)
{
    key(question, TT_KEY_ENTER, 0);
    while (tt_wait(&event, 100) > 0)
        if (event.type == TT_EVENT_ANSWER) {
            CHECK(event.item == question && event.window == window);
            CHECK(tt_answer(question, name, size) == (int)strlen(name));
            return event.value;
        }
    return -1;
}

static void wait_for_list(int question)
{
    for (int i = 0; i < 500; i++) { /* until all fonts are known */
        char text[100] = "";
        settle();
        tt_cell(list(question, 0), tt_count(list(question, 0)) - 1, 0, text, sizeof text);
        if (strncmp(text, "Looking", 7) != 0)
            return;
    }
    CHECK(!"the fonts never came");
}

static int ask(const char *name, int size, int flags)
{
    int question = tt_ask_font(window, "Font", name, size, flags);

    CHECK(question > 0);
    wait_for_list(question);
    return question;
}

/* ---- Our own fonts ---- */

static int find_original(const char *wanted, char *path, int size)
{
    char command[1100];
    FILE *found;
    size_t count;

    snprintf(command, sizeof command,
             "fc-match -f '%%{file}' '%s:lang=en:scalable=true:color=false' 2> /dev/null", wanted);
    found = popen(command, "r");
    count = found == NULL ? 0 : fread(path, 1, (size_t)size - 1, found);
    path[count] = '\0';
    return found != NULL && pclose(found) == 0 && path[0] == '/';
}

/* A family with a bold style whose letters really all have the same width. "monospace" can be one
 * where a few have not: some versions of Liberation Mono are like that. */
static int find_same_width_family(char *family, int size)
{
    FILE *found = popen("fc-list -f '%{family[0]}\\n' ':spacing=100:weight=200:slant=0:lang=en:"
                        "fontformat=TrueType:scalable=true' 2> /dev/null | "
                        "grep -x '[A-Za-z0-9 ]*' | sort | head -n 1", "r");
    int is_found = found != NULL && fgets(family, size, found) != NULL;

    if (found != NULL)
        pclose(found);
    family[strcspn(family, "\n")] = '\0';
    return is_found && family[0] != '\0';
}

static void own_path(char *path, int size, int number)
{
    snprintf(path, (size_t)size, "%s/%d%s", place, number, strrchr(original[number], '.'));
}

/* Only the first bytes, if there shall not be more. */
static void copy_file(const char *original_path, const char *path, long most)
{
    FILE *from = fopen(original_path, "rb");
    FILE *to = fopen(path, "wb");
    int byte;

    CHECK(from != NULL && to != NULL);
    while (from != NULL && to != NULL && most-- > 0 && (byte = getc(from)) != EOF)
        putc(byte, to);
    if (from != NULL)
        fclose(from);
    if (to != NULL)
        CHECK(fclose(to) == 0);
}

static void copy_font(int number, long most)
{
    char path[1000];

    own_path(path, sizeof path, number);
    copy_file(original[number], path, most);
}

static void write_settings(const char *name, const char *folder)
{
    char path[1000];
    FILE *file;

    snprintf(path, sizeof path, "%s/%s", place, name);
    file = fopen(path, "w");
    CHECK(file != NULL);
    if (file == NULL)
        exit(1);
    fprintf(file, "<?xml version=\"1.0\"?><!DOCTYPE fontconfig SYSTEM \"fonts.dtd\"><fontconfig>"
                  "<dir>%s</dir><cachedir>%s/cache-%s</cachedir>"
                  "<config><rescan><int>1</int></rescan></config></fontconfig>\n",
            folder, place, name);
    CHECK(fclose(file) == 0);
}

static void use_settings(const char *name)
{
    char path[1000];

    snprintf(path, sizeof path, "%s/%s", place, name);
    setenv("FONTCONFIG_FILE", path, 1);
}

/* What the list says of a font: a text of its own for each, in three parts. */
static void learn_names(void)
{
    size_t length = 0;
    char *text;

    CHECK(tti_can_list_fonts());
    text = tti_system_fonts_text("", &length);
    CHECK(text != NULL && length > 0 && text[0] == '\0' && text[length - 1] == '\0');
    for (const char *at = text + 1; text != NULL && at < text + length;) {
        const char *family = at + strlen(at) + 1;
        const char *style = family + strlen(family) + 1;
        int is_same = 0, slant, width, weight;
        char *name;
        CHECK(sscanf(at, "%d %d %d %d", &is_same, &slant, &width, &weight) == 4);
        name = !is_same ? other : weight > 100 ? bold : same_width;
        CHECK(name[0] == '\0');
        snprintf(name, sizeof same_width, "exact:%s:%s", family, style);
        at = style + strlen(style) + 1;
    }
    free(text);
    text = tti_system_fonts_text("sans", &length);
    CHECK(text != NULL && text[0] != '\0'); /* what fits this name */
    free(text);
}

static void clean(const char *path)
{
    DIR *folder = opendir(path);
    const struct dirent *entry;

    while (folder != NULL && (entry = readdir(folder)) != NULL) {
        char inner[2000];
        if (entry->d_name[0] == '.' &&
            (entry->d_name[1] == '\0' || strcmp(entry->d_name, "..") == 0))
            continue;
        snprintf(inner, sizeof inner, "%s/%s", path, entry->d_name);
        if (unlink(inner) != 0)
            clean(inner);
    }
    if (folder != NULL)
        closedir(folder);
    CHECK(rmdir(path) == 0);
}

/* ---- The checks ---- */

static void check_arguments(void)
{
    CHECK(tt_ask_font(0, "Font", "", 16, 0) == TT_ERROR_HANDLE);
    CHECK(tt_ask_font(button, "Font", "", 16, 0) == TT_ERROR_HANDLE);
    CHECK(tt_ask_font(window, NULL, "", 16, 0) == TT_ERROR_VALUE);
    CHECK(tt_ask_font(window, "Font", NULL, 16, 0) == TT_ERROR_VALUE);
    CHECK(tt_ask_font(window, "Font", "", 7, 0) == TT_ERROR_VALUE);
    CHECK(tt_ask_font(window, "Font", "", 201, 0) == TT_ERROR_VALUE);
    CHECK(tt_ask_font(window, "Font", "", 16, 2) == TT_ERROR_VALUE);
}

static void check_choosing(void)
{
    int question = ask("", 16, TT_FONT_SAME_WIDTH);
    char name[1000] = "?";
    char family[600];
    int rows;

    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(strcmp(chosen(question, 1), "Normal") == 0 && has(field(question, STYLE), "Normal"));
    CHECK(strcmp(chosen(question, 2), "16") == 0 && tt_count(list(question, 2)) == 2);
    CHECK(has_frame(list(question, 0)) && is_drawn_completely());
    rows = tt_count(list(question, 0));
    CHECK(value(part(question, TTI_CHECK, 0)) == 1);
    click(part(question, TTI_CHECK, 0));
    CHECK(tt_count(list(question, 0)) > rows);
    click(part(question, TTI_CHECK, 0));
    CHECK(tt_count(list(question, 0)) == rows && rows == 2);

    /* Another font keeps the size, and has a normal style at first. */
    tt_set_focus(list(question, 0));
    key(question, TT_KEY_DOWN, 0);
    settle();
    snprintf(family, sizeof family, "%s", chosen(question, 0));
    CHECK(strncmp(same_width + 6, family, strlen(family)) == 0);
    CHECK(strcmp(chosen(question, 1), strrchr(same_width, ':') + 1) == 0);
    CHECK(strcmp(chosen(question, 2), "16") == 0 && tt_count(list(question, 2)) > 20);
    CHECK(is_drawn_completely());

    write_into(question, SIZE, "7");
    CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)) && value(list(question, 2)) == -1);
    CHECK(answer(question, name, sizeof name) == -1);
    write_into(question, SIZE, "201");
    CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)));
    write_into(question, SIZE, "2x");
    CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)));
    write_into(question, SIZE, "24");
    CHECK(is_enabled(part(question, TTI_BUTTON, CONFIRM)));
    CHECK(strcmp(chosen(question, 2), "24") == 0);
    write_into(question, SIZE, "19"); /* not in the list, but possible */
    CHECK(value(list(question, 2)) == -1);
    if (bold[0] != '\0') {
        write_into(question, STYLE, "nothing");
        CHECK(value(list(question, 1)) == -1);
        CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)));
        write_into(question, STYLE, ""); /* back to the one before */
        CHECK(strcmp(chosen(question, 1), strrchr(same_width, ':') + 1) == 0);
        CHECK(is_enabled(part(question, TTI_BUTTON, CONFIRM)));
        write_into(question, STYLE, "nothing");
        write_into(question, STYLE, "bold");
        CHECK(is_enabled(part(question, TTI_BUTTON, CONFIRM)));
        CHECK(strcmp(chosen(question, 1), strrchr(bold, ':') + 1) == 0);
        CHECK(has(field(question, STYLE), "bold"));
    }
    CHECK(answer(question, name, sizeof name) == 19);
    CHECK(strcmp(name, bold[0] != '\0' ? bold : same_width) == 0);
    CHECK(tt_set_font(button, name, 19) == 0);
}

/* Each exact name is a font of its own, and looks like it. */
static void check_exact(void)
{
    const tti_picture *picture = &tti_windows[tti_window_find(window)].picture;
    size_t size;
    unsigned char *normal;

    if (bold[0] == '\0')
        return;
    CHECK(tt_set_font(button, same_width, 30) == 0);
    settle();
    size = (size_t)picture->stride * (size_t)picture->height;
    normal = malloc(size);
    CHECK(normal != NULL);
    memcpy(normal, picture->bits, size);
    CHECK(tt_set_font(button, bold, 30) == 0);
    settle();
    CHECK(size == (size_t)picture->stride * (size_t)picture->height &&
          memcmp(normal, picture->bits, size) != 0);
    CHECK(tt_set_font(button, same_width, 30) == 0);
    settle();
    CHECK(size == (size_t)picture->stride * (size_t)picture->height &&
          memcmp(normal, picture->bits, size) == 0);
    free(normal);
}

/* Who looks through fonts leaves nothing behind: only what the program uses stays. */
static void check_forgotten(void)
{
    const tti_font *font;
    const struct tti_outlines *kept;
    int question, second, area;

    CHECK(tt_set_font(button, same_width, 30) == 0);
    font = tti_items[tti_item_find(button)].font;
    kept = font->outlines;
    question = ask(same_width, 24, 0);
    write_into(question, SIZE, "41");
    CHECK(tti_system_font(same_width, 41, &font) == 0 && font->outlines != NULL);
    CHECK(tt_close(question) == 0);
    CHECK(font->outlines == NULL);
    font = tti_items[tti_item_find(button)].font;
    CHECK(font->outlines == kept && font->height == 30);

    /* A text area keeps its own, too: as in the manual, it gets the answer. */
    second = tt_window("Text", 2);
    area = tt_area(second, "text");
    CHECK(tt_show(second) == 0);
    question = ask("", 16, 0);
    CHECK(tt_set_font(area, same_width, 24) == 0);
    font = tti_items[tti_item_find(area)].field->breaks.font;
    CHECK(tt_close(question) == 0);
    CHECK(font->outlines != NULL && font->height == 24);
    for (int size = 30; size < 130; size++) /* more than there are places */
        CHECK(tt_set_font(button, same_width, size) == 0);
    CHECK(font->outlines != NULL && font->height == 24);
    CHECK(tt_close(second) == 0 && tt_set_font(button, "", 16) == 0);
    CHECK(font->outlines == NULL);
}

/* The built-in letters are bold on buttons, and only there. */
static void check_boldness(void)
{
    int second = tt_window("Label", 2);
    int label = tt_label(second, "Letters");

    CHECK(tt_set_font(label, "", 16) == 0 && tt_set_font(button, "", 16) == 0);
    CHECK(tti_items[tti_item_find(label)].font == &tti_font_normal);
    CHECK(tti_items[tti_item_find(button)].font == &tti_font_bold);
    CHECK(tt_close(second) == 0);
}

/* The built-in font has only two sizes. */
static void check_built_in(void)
{
    char name[1000] = "?";
    int question = ask(same_width, 24, 0);

    CHECK(strcmp(chosen(question, 2), "24") == 0);
    tt_set_focus(list(question, 0));
    key(question, TT_KEY_HOME, 0);
    settle();
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(strcmp(chosen(question, 2), "32") == 0 && has(field(question, SIZE), "32"));
    CHECK(answer(question, name, sizeof name) == 32 && name[0] == '\0');
}

/* It opens with what the program has. */
static void check_beginning(void)
{
    char name[1000] = "?";
    int question = ask(other, 40, TT_FONT_SAME_WIDTH);

    /* It is not among those that are shown, but it stays until the user takes another one. */
    CHECK(value(list(question, 0)) == -1 && strcmp(chosen(question, 2), "40") == 0);
    CHECK(answer(question, name, sizeof name) == 40 && strcmp(name, other) == 0);
    question = ask(same_width, 40, 0);
    CHECK(strncmp(same_width + 6, chosen(question, 0), strlen(chosen(question, 0))) == 0);
    key(question, TT_KEY_ESCAPE, 0);
    while (tt_wait(&event, 100) > 0 && event.type != TT_EVENT_ANSWER)
        ;
    CHECK(event.type == TT_EVENT_ANSWER && event.value == 0);
    /* Whatever fontconfig takes for this, it is one of ours. */
    question = ask("no such font", 40, 0);
    CHECK(value(list(question, 0)) > 0);
    CHECK(answer(question, name, sizeof name) == 40 && strncmp(name, "exact:", 6) == 0);
    /* The size of the built-in one is the nearest. */
    question = ask("", 40, 0);
    CHECK(answer(question, name, sizeof name) == 32 && name[0] == '\0');
}

static void check_search(void)
{
    char name[1000] = "?";
    char part_of[sizeof same_width];
    int question = ask("", 16, 0);
    const char *family;

    CHECK(tt_count(list(question, 0)) >= 3);
    key(question, 'F', TT_CTRL); /* with Caps Lock */
    settle();
    CHECK(has_frame(field(question, SEARCH)));
    write_into(question, SEARCH, "zzzz");
    CHECK(tt_count(list(question, 0)) == 1 && value(list(question, 0)) == -1);
    CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)));
    CHECK(answer(question, name, sizeof name) == -1);
    write_into(question, SEARCH, "ERMÌN"); /* neither capitals nor accents matter */
    CHECK(tt_count(list(question, 0)) == 1 && value(list(question, 0)) == 0);
    CHECK(is_enabled(part(question, TTI_BUTTON, CONFIRM)));
    /* The first one that is found is chosen, so Enter takes what is seen. */
    snprintf(part_of, sizeof part_of, "%s", same_width + 6);
    if (strchr(part_of, ':') != NULL)
        *strchr(part_of, ':') = '\0';
    write_into(question, SEARCH, part_of);
    family = chosen(question, 0);
    CHECK(strncmp(same_width + 6, family, strlen(family)) == 0);
    CHECK(answer(question, name, sizeof name) == 16);
    CHECK(strcmp(name, same_width) == 0);

    question = ask(same_width, 30, 0);
    write_into(question, SEARCH, part_of);
    click(part(question, TTI_BUTTON, USUAL));
    CHECK(has(field(question, SEARCH), "") && has(field(question, SIZE), "16"));
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(tt_count(list(question, 0)) >= 3);
    CHECK(tt_close(question) == 0);
}

/* The font is there no more: the built-in one, and not what looks like it. */
static void check_gone(void)
{
    char path[1000];
    char name[1000] = "?";
    int question;

    CHECK(tt_set_font(button, "exact:No Such Font:Regular", 23) == 1);
    CHECK(tti_items[tti_item_find(button)].font->height == 16);
    CHECK(tt_set_font(button, "exact:No Such Font:Regular", 24) == 1);
    CHECK(tti_items[tti_item_find(button)].font->height == 32);
    CHECK(tt_set_font(button, "exact:no style", 24) == 1);
    CHECK(tt_set_font(button, "exact:", 24) == 1);
    CHECK(tt_set_font(button, "", 16) == 0);
    question = ask("exact:No Such Font:Regular", 24, 0);
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(answer(question, name, sizeof name) == 32 && name[0] == '\0');

    /* It goes, or breaks, while its window is open. */
    for (int damaged = 0; damaged < 2; damaged++) {
        CHECK(tt_set_font(button, "", 16) == 0);
        tti_system_fonts_forget();
        own_path(path, sizeof path, 2);
        question = ask("", 16, 0);
        let_a_second_pass();
        CHECK(unlink(path) == 0);
        if (damaged)
            copy_font(2, 200);
        CHECK(tt_set_font(button, other, 30) == 1);
        for (int i = 0; i < tt_count(list(question, 0)); i++) {
            const char *family = chosen(question, 0);
            if (strncmp(other + 6, family, strlen(family)) == 0 && family[0] != '\0')
                break;
            key(question, TT_KEY_DOWN, 0);
            settle();
        }
        CHECK(!is_enabled(part(question, TTI_BUTTON, CONFIRM)));
        CHECK(answer(question, name, sizeof name) == -1);
        CHECK(is_drawn_completely());
        click(part(question, TTI_BUTTON, USUAL));
        CHECK(answer(question, name, sizeof name) == 16 && name[0] == '\0');
        /* The next window has only fonts that can be used: this one is left out, until it is
         * there again. */
        question = ask("", 16, 0);
        CHECK(!has_row(question, other));
        CHECK(tt_close(question) == 0);
        let_a_second_pass();
        CHECK(unlink(path) == (damaged ? 0 : -1));
        copy_font(2, 1L << 30);
        question = ask("", 16, 0);
        CHECK(has_row(question, other));
        CHECK(tt_close(question) == 0);
    }
    CHECK(tt_set_font(button, other, 30) == 0);
}

static void open_window(void)
{
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Fonts", 2);
    button = tt_button(window, "Letters");
    CHECK(tt_show(window) == 0);
    settle();
}

/* Fonts that a system can have, but that nobody has here. They are copies of others, and
 * fontconfig says of them what we want. */
static const struct {
    const char *family, *style;
    int spacing, slant, width, weight, version;
    int source; /* which file it is */
} strange[] = {
    {"Mix", "Regular", 100, 0, 100, 80, 1, 0},
    {"Mix", "Semibold", 100, 0, 100, 180, 1, 0},
    {"Mix", "Bold", 0, 0, 100, 200, 1, 2}, /* not the same width as the others */
    {"Mix", "Italic", 100, 100, 100, 80, 1, 0},
    {"Mix", "Bold Italic", 100, 100, 100, 200, 1, 0},
    {"Mix", "Regular", 100, 0, 75, 80, 0, 0}, /* there twice, but not side by side */
    {"Mix", "Bold", 100, 0, 75, 200, 0, 0},
    {"Plain", "Book", 100, 0, 100, 80, 1, 0},
    {"Plain", "Heavy", 100, 0, 100, 210, 1, 0},
    {"Plain", "Oblique", 100, 110, 100, 80, 1, 0},
    {"Twin", "Regular", 100, 0, 100, 80, 1, 0},
    {"Twin", "Regular", 0, 0, 100, 80, 2, 2}, /* the newer one */
    {"Twice", "Regular", 90, 0, 100, 80, 1, 0}, /* some letters twice as wide */
    {"Vardas", "Regular", 100, 0, 100, 80, 1, 0}, /* and an English name, see below */
    {"Foreign", "Regular", 100, 0, 100, 80, 1, 0}, /* no plain letters */
    {"Bad", "Reg:ular", 100, 0, 100, 80, 1, 0},
    {"Bad&#9;tab", "Regular", 100, 0, 100, 80, 1, 0},
};
enum { STRANGE = sizeof strange / sizeof *strange };

static void write_strange(void)
{
    char path[1000];
    FILE *file;

    snprintf(path, sizeof path, "%s/strange", place);
    file = fopen(path, "w");
    CHECK(file != NULL);
    fprintf(file, "<?xml version=\"1.0\"?><!DOCTYPE fontconfig SYSTEM \"fonts.dtd\"><fontconfig>"
                  "<dir>%s/many</dir><cachedir>%s/cache-strange</cachedir>\n", place, place);
    for (int i = 0; i < STRANGE; i++)
        fprintf(file,
                "<match target=\"scan\"><test name=\"file\"><string>%s/many/%d.ttf</string></test>"
                "<edit name=\"family\"><string>%s</string></edit>"
                "<edit name=\"familylang\"><string>en</string></edit>"
                "<edit name=\"style\"><string>%s</string></edit>"
                "<edit name=\"stylelang\"><string>en</string></edit>"
                "<edit name=\"spacing\"><int>%d</int></edit>"
                "<edit name=\"slant\"><int>%d</int></edit>"
                "<edit name=\"width\"><int>%d</int></edit>"
                "<edit name=\"weight\"><int>%d</int></edit>"
                "<edit name=\"fontversion\"><int>%d</int></edit></match>\n",
                place, i, strange[i].family, strange[i].style, strange[i].spacing,
                strange[i].slant, strange[i].width, strange[i].weight, strange[i].version);
    fprintf(file, "<match target=\"scan\"><test name=\"family\"><string>Vardas</string></test>"
                  "<edit name=\"family\" mode=\"append\"><string>Name</string></edit>"
                  "<edit name=\"familylang\"><string>lt</string></edit>"
                  "<edit name=\"familylang\" mode=\"append\"><string>en</string></edit></match>\n"
                  "<match target=\"scan\"><test name=\"family\"><string>Foreign</string></test>"
                  "<edit name=\"charset\"><charset><int>0x105</int></charset></edit></match>\n"
                  "</fontconfig>\n");
    CHECK(fclose(file) == 0);
}

/* The rows of a list, in one text. */
static const char *rows_of(int item)
{
    static char all[2000];
    char text[300];

    all[0] = '\0';
    for (int i = 0; i < tt_count(item); i++)
        if (tt_cell(item, i, 0, text, sizeof text) >= 0)
            snprintf(all + strlen(all), sizeof all - strlen(all), "%s|", text);
    return all;
}

static int shows(int item, const char *rows)
{
    if (strcmp(rows_of(item), rows) == 0)
        return 1;
    fprintf(stderr, "%s and not %s\n", rows_of(item), rows);
    return 0;
}

/* What the user wants stays, also when a font on the way does not have it. */
static void check_wishes(void)
{
    char name[1000] = "?";
    int question = ask("exact:Mix:Bold Italic", 20, 0);

    CHECK(shows(list(question, 0), "Terminus (built in)|Mix|Name|Plain|Twice|Twin|"));
    CHECK(shows(list(question, 1), "Regular|Semibold|Bold|Italic|Bold Italic|"));
    /* The letters of "built in" are found, too: there the size is 16, and the style Normal. */
    write_into(question, SEARCH, "i");
    write_into(question, SEARCH, "built");
    CHECK(strcmp(chosen(question, 2), "16") == 0);
    write_into(question, SEARCH, "plain");
    CHECK(strcmp(chosen(question, 1), "Oblique") == 0); /* a slanted one is most like it */
    write_into(question, SEARCH, "mix");
    CHECK(strcmp(chosen(question, 1), "Bold Italic") == 0);
    CHECK(answer(question, name, sizeof name) == 20 && strcmp(name, "exact:Mix:Bold Italic") == 0);

    question = ask("exact:Mix:Bold", 20, 0);
    tt_set_focus(list(question, 0));
    key(question, TT_KEY_HOME, 0);
    settle();
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    key(question, TT_KEY_END, 0);
    settle();
    CHECK(strcmp(chosen(question, 0), "Twin") == 0 && strcmp(chosen(question, 2), "20") == 0);
    write_into(question, SEARCH, "plain");
    CHECK(strcmp(chosen(question, 1), "Heavy") == 0);
    CHECK(tt_close(question) == 0);
}

static void check_styles(void)
{
    char name[1000] = "?";
    int question = ask("exact:Mix:Regular", 20, 0);

    /* Down reaches each of them once. */
    tt_set_focus(list(question, 1));
    for (int i = 0; i < 4; i++) {
        CHECK(value(list(question, 1)) == i);
        key(question, TT_KEY_DOWN, 0);
        settle();
    }
    CHECK(strcmp(chosen(question, 1), "Bold Italic") == 0);
    write_into(question, STYLE, "bold"); /* and not Semibold, which comes first */
    CHECK(strcmp(chosen(question, 1), "Bold") == 0);
    /* Now only those of the same width: Bold is none of them. */
    click(part(question, TTI_CHECK, 0));
    CHECK(shows(list(question, 0), "Terminus (built in)|Mix|Name|Plain|Twice|"));
    write_into(question, SEARCH, "twice");
    write_into(question, SEARCH, "mix");
    CHECK(shows(list(question, 1), "Regular|Semibold|Italic|Bold Italic|"));
    CHECK(strcmp(chosen(question, 1), "Semibold") == 0);
    write_into(question, SEARCH, "");
    click(part(question, TTI_CHECK, 0));
    write_into(question, SEARCH, "tw");
    CHECK(strcmp(chosen(question, 0), "Mix") != 0);
    write_into(question, SEARCH, "twin");
    CHECK(strcmp(chosen(question, 0), "Twin") == 0);
    write_into(question, SEARCH, "t");
    CHECK(strcmp(chosen(question, 0), "Twin") == 0); /* it can be seen, so it stays */
    click(part(question, TTI_CHECK, 0));
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0); /* Twin cannot any more */
    CHECK(answer(question, name, sizeof name) == 16 && name[0] == '\0');
}

/* A child, as below. */
static int check_strange(void)
{
    const tti_font *font;
    char many[1000];

    snprintf(many, sizeof many, "%s/many", place);
    CHECK(mkdir(many, 0700) == 0);
    for (int i = 0; i < STRANGE; i++) {
        char path[1100];
        snprintf(path, sizeof path, "%s/%d.ttf", many, i);
        copy_file(original[strange[i].source], path, 1L << 30);
    }
    write_strange();
    use_settings("strange");
    open_window();
    check_wishes();
    check_styles();
    CHECK(tti_system_font("exact:Twin:Regular", 30, &font) == 0);
    CHECK(tti_text_width(font, "iii") < tti_text_width(font, "WWW")); /* the newer one */
    CHECK(tti_system_font("exact:Mix:Regular", 30, &font) == 0);
    CHECK(tti_text_width(font, "iii") == tti_text_width(font, "WWW"));
    tt_quit();
    clean(many); /* the others look here, too */
    return CHECK_RESULT();
}

/* fontconfig sees the fonts of the system for the first time, which takes long. The window is
 * there nevertheless. In a process of its own, because fontconfig reads its settings once. */
static int check_slow_list(void)
{
    char all[1000];
    int question;
    int count;

    snprintf(all, sizeof all, "%s", original[0]);
    for (int i = 0; i < 2 && strrchr(all, '/') != all; i++)
        *strrchr(all, '/') = '\0';
    write_settings("slow", all);
    use_settings("slow");
    open_window();
    question = tt_ask_font(window, "Font", "", 16, 0);
    count = tt_count(list(question, 0));
    CHECK(question > 0 && strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(tt_close(question) == 0); /* in the middle of it */
    question = ask("", 16, 0);
    CHECK(tt_count(list(question, 0)) >= count);
    CHECK(strcmp(chosen(question, 0), "Terminus (built in)") == 0);
    CHECK(tt_close(question) == 0);
    tt_quit();
    return CHECK_RESULT();
}

/* Another one, which does not wait for the list before the user writes. Enter takes what is
 * seen then. */
static int check_early_search(void)
{
    char all[1000], name[1000] = "?";
    char family[600];
    int question;

    snprintf(all, sizeof all, "%s", original[0]);
    for (int i = 0; i < 2 && strrchr(all, '/') != all; i++)
        *strrchr(all, '/') = '\0';
    write_settings("early", all);
    use_settings("early");
    open_window();
    snprintf(family, sizeof family, "%s", system_family);
    question = tt_ask_font(window, "Font", "", 16, 0);
    write_into(question, SEARCH, family);
    wait_for_list(question);
    CHECK(strcmp(chosen(question, 0), family) == 0);
    CHECK(answer(question, name, sizeof name) == 16);
    CHECK(strncmp(name, "exact:", 6) == 0 && strncmp(name + 6, family, strlen(family)) == 0);
    tt_quit();
    return CHECK_RESULT();
}

/* Where there are no other fonts: a small window with two sizes. */
static void check_few(void)
{
    char name[1000] = "?";
    int question = tt_ask_font(window, "Font", "exact:No Such Font:Regular", 24, 0);

    settle();
    CHECK(question > 0 && list(question, 2) == 0 && field(question, 0) == 0);
    CHECK(shows(list(question, 0), "Terminus (built in)|") && shows(list(question, 1), "16|32|"));
    CHECK(strcmp(chosen(question, 1), "32") == 0 && is_drawn_completely());
    tt_set_focus(list(question, 1));
    key(question, TT_KEY_UP, 0);
    settle();
    CHECK(answer(question, name, sizeof name) == 16 && name[0] == '\0');
    question = tt_ask_font(window, "Font", "", 32, TT_FONT_SAME_WIDTH);
    settle();
    click(part(question, TTI_BUTTON, USUAL));
    CHECK(answer(question, name, sizeof name) == 16);
    question = tt_ask_font(window, "Font", "", 16, 0);
    settle();
    click(part(question, TTI_BUTTON, CANCEL));
    CHECK(tti_item_find(question) < 0 || tt_close(question) == 0);
    CHECK(tt_set_font(button, "exact:No Such Font:Regular", 24) == 1);
}

static void in_a_child(int (*check)(void))
{
    int status = 0;
    pid_t child = fork();

    if (child == 0)
        exit(check());
    CHECK(waitpid(child, &status, 0) == child && status == 0);
}

int main(void)
{
    char family[200] = "";
    char wanted[3][300];

    setenv("TT_SCALE", "1", 1);
    if (!tti_can_list_fonts()) {
        open_window();
        check_few();
        tt_quit();
        return CHECK_RESULT();
    }
    if (!find_same_width_family(family, sizeof family))
        return 77;
    snprintf(wanted[0], sizeof wanted[0], "%s:style=Book,Regular,Roman", family);
    snprintf(wanted[1], sizeof wanted[1], "%s:bold", family);
    snprintf(wanted[2], sizeof wanted[2], "sans");
    for (int i = 0; i < 3; i++)
        if (!find_original(wanted[i], original[i], sizeof original[i]))
            return 77;
    if (mkdtemp(place) == NULL)
        return 77;
    snprintf(system_family, sizeof system_family, "%s", family);
    in_a_child(check_slow_list);
    in_a_child(check_early_search);
    in_a_child(check_strange);
    for (int i = 0; i < 3; i++)
        copy_font(i, 1L << 30);
    write_settings("own", place);
    use_settings("own");
    open_window();
    learn_names();
    if (same_width[0] == '\0' || other[0] == '\0') {
        fprintf(stderr, "this system has no two fonts for this test\n");
        clean(place);
        return 77;
    }
    check_arguments();
    check_choosing();
    check_exact();
    check_forgotten();
    check_boldness();
    check_built_in();
    check_beginning();
    check_search();
    check_gone();
    tt_quit();
    clean(place);
    return CHECK_RESULT();
}
