/* Compares what was drawn with a stored picture. */
#ifndef STORED_H
#define STORED_H

#include "check.h"
#include "look.h"
#include "picture.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *stored_directory;
static const char *output_directory;

/* PBM, the plainest picture format: a short text, then one bit per pixel with
 * the leftmost pixel in the highest bit. */
static unsigned char *as_pbm(const tti_picture *picture, size_t *size)
{
    char head[40];
    int length = snprintf(head, sizeof head, "P4\n%d %d\n", picture->width, picture->height);
    size_t bytes = (size_t)picture->stride * (size_t)picture->height;
    unsigned char *file = malloc((size_t)length + bytes);

    if (file == NULL)
        exit(2);
    memcpy(file, head, (size_t)length);
    for (size_t i = 0; i < bytes; i++) {
        int turned = 0;
        for (int bit = 0; bit < 8; bit++)
            if (picture->bits[i] >> bit & 1)
                turned |= 0x80 >> bit;
        file[(size_t)length + i] = (unsigned char)turned;
    }
    *size = (size_t)length + bytes;
    return file;
}

static void compare(const char *name, const tti_picture *picture)
{
    char path[1000];
    size_t size;
    unsigned char *drawn = as_pbm(picture, &size);
    unsigned char *stored = malloc(size + 1);
    size_t stored_size = 0;
    FILE *file;

    snprintf(path, sizeof path, "%s/%s-%dx.pbm", output_directory, name, picture->scale);
    file = fopen(path, "wb");
    if (file == NULL || stored == NULL)
        exit(2);
    fwrite(drawn, 1, size, file);
    fclose(file);

    snprintf(path, sizeof path, "%s/%s-%dx.pbm", stored_directory, name, picture->scale);
    file = fopen(path, "rb");
    if (file != NULL) {
        stored_size = fread(stored, 1, size + 1, file);
        fclose(file);
    }
    if (stored_size != size || memcmp(stored, drawn, size) != 0) {
        fprintf(stderr, "%s differs from what was drawn\n", path);
        check_failures++;
    }
    free(drawn);
    free(stored);
}

static void start(tti_picture *picture, int width, int height, int scale)
{
    if (tti_picture_resize(picture, width * scale, height * scale, scale) != 0)
        exit(2);
}

#endif
