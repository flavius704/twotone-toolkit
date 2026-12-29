/* What the user can choose as ink and paper. No server is needed for that. */
#include "check.h"
#include "colours.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int is(tti_pair pair, uint32_t ink, uint32_t paper)
{
    return pair.ink == ink && pair.paper == paper;
}

static void check_texts(void)
{
    static const struct {
        const char *text;
        uint32_t ink, paper;
    } good[] = {{"black on white", 0, 0xFFFFFF}, {"white on black", 0xFFFFFF, 0},
                {"green on black", 0x33FF33, 0}, {"amber on black\n", 0xFFB000, 0},
                {"  #12abEF\ton   #000001 \r\nwhatever", 0x12ABEF, 0x000001}};
    static const char *const bad[] = {"", "\n", "black", "black on", "black on ", "on white",
                                      "black white", "black onwhite", "blackon white",
                                      "Black on White", "black on black", "#000000 on black",
                                      "#12345 on white", "#1234567 on white", "#12345G on white",
                                      "123456 on white", "black on white!", "black on white on x",
                                      "#\xFF\xFF\xFF\xFF\xFF\xFF on white", "black\non white"};
    tti_pair pair;

    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        pair = (tti_pair){1, 2};
        CHECK(tti_pair_read(good[i].text, &pair) && is(pair, good[i].ink, good[i].paper));
    }
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        pair = (tti_pair){1, 2};
        CHECK(!tti_pair_read(bad[i], &pair) && is(pair, 1, 2));
    }
}

static void write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");

    CHECK(file != NULL && fputs(text, file) >= 0);
    fclose(file);
}

static void check_file(void)
{
    const char *tmp = getenv("TMPDIR");
    char root[300];
    char folder[340];
    char file[360];

    snprintf(root, sizeof root, "%s/twotone-XXXXXX", tmp == NULL ? "/tmp" : tmp);
    CHECK(mkdtemp(root) != NULL);
    snprintf(folder, sizeof folder, "%s/twotone", root);
    snprintf(file, sizeof file, "%s/colours", folder);
    CHECK(mkdir(folder, 0700) == 0);
    setenv("XDG_CONFIG_HOME", root, 1);
    unsetenv("TT_COLOURS");

    tti_scheme_read(); /* there is no file */
    CHECK(is(tti_scheme, 0, 0xFFFFFF) && !tti_scheme_is_light());
    write_file(file, "green on black\n");
    tti_scheme_read();
    CHECK(is(tti_scheme, 0x33FF33, 0) && tti_scheme_is_light());
    /* For a single program. What makes no sense counts as if it was not there. */
    setenv("TT_COLOURS", "amber on black", 1);
    tti_scheme_read();
    CHECK(is(tti_scheme, 0xFFB000, 0));
    setenv("TT_COLOURS", "pink on elephants", 1);
    tti_scheme_read();
    CHECK(is(tti_scheme, 0x33FF33, 0));
    unsetenv("TT_COLOURS");
    write_file(file, "");
    tti_scheme_read();
    CHECK(is(tti_scheme, 0, 0xFFFFFF));
    CHECK(unlink(file) == 0 && mkdir(file, 0700) == 0); /* a folder in its place */
    tti_scheme_read();
    CHECK(is(tti_scheme, 0, 0xFFFFFF));
    CHECK(rmdir(file) == 0 && mkfifo(file, 0600) == 0); /* and what nobody writes to */
    tti_scheme_read();
    CHECK(is(tti_scheme, 0, 0xFFFFFF));
    CHECK(unlink(file) == 0 && rmdir(folder) == 0);

    /* Without a folder of its own for settings. */
    setenv("HOME", root, 1);
    unsetenv("XDG_CONFIG_HOME");
    snprintf(folder, sizeof folder, "%s/.config", root);
    CHECK(mkdir(folder, 0700) == 0);
    snprintf(folder, sizeof folder, "%s/.config/twotone", root);
    CHECK(mkdir(folder, 0700) == 0);
    snprintf(file, sizeof file, "%s/colours", folder);
    write_file(file, "white on black");
    tti_scheme_read();
    CHECK(is(tti_scheme, 0xFFFFFF, 0));
    CHECK(unlink(file) == 0 && rmdir(folder) == 0);
    snprintf(folder, sizeof folder, "%s/.config", root);
    CHECK(rmdir(folder) == 0 && rmdir(root) == 0);
}

int main(void)
{
    check_texts();
    check_file();
    return CHECK_RESULT();
}
