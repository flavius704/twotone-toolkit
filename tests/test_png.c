/* The PNG file of a picture, read by a small reader of our own. Programs of others read one in
 * drive_text.py. */
#include "check.h"
#include "picture.h"
#include "png.h"
#include "twotone.h"

#include <string.h>

static unsigned char *bytes; /* of the file */
static int64_t length;
static unsigned char *rows; /* what was packed into it */
static int64_t row_bytes;
static int chunks;

static uint32_t number(const unsigned char *at)
{
    return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}

/* As the specification describes it, one bit after the other. */
static uint32_t slow_sum(const unsigned char *at, int64_t count)
{
    uint32_t sum = 0xFFFFFFFF;

    for (int64_t i = 0; i < count * 8; i++) {
        uint32_t bit = (uint32_t)(at[i / 8] >> (i % 8)) & 1;
        sum = (sum & 1) != bit ? 0xEDB88320 ^ (sum >> 1) : sum >> 1;
    }
    return ~sum;
}

/* The next chunk: where its data begin, or NULL. */
static const unsigned char *chunk(int64_t *at, const char *name, int64_t *size)
{
    const unsigned char *start = bytes + *at;

    *size = 0;
    if (length - *at < 12 || (int64_t)number(start) > length - *at - 12 ||
        memcmp(start + 4, name, 4) != 0)
        return NULL;
    *size = number(start);
    CHECK(number(start + 8 + *size) == slow_sum(start + 4, 4 + *size));
    *at += 12 + *size;
    chunks++;
    return start + 8;
}

/* All blocks together, and the sum behind them. */
static void unpack(const unsigned char *stream, int64_t size, int64_t wanted)
{
    int64_t at = 2;
    int is_last = 0;
    uint32_t low = 1;
    uint32_t high = 0;

    CHECK(size > 6 && (stream[0] * 256 + stream[1]) % 31 == 0 && stream[0] == 0x78);
    while (!is_last && at + 5 <= size) {
        int count = stream[at + 1] | stream[at + 2] << 8;
        int inverse = stream[at + 3] | stream[at + 4] << 8;
        is_last = stream[at];
        CHECK(stream[at] <= 1 && (count ^ inverse) == 0xFFFF);
        at += 5;
        if (count > size - at || count > wanted - row_bytes)
            break;
        memcpy(rows + row_bytes, stream + at, (size_t)count);
        row_bytes += count;
        at += count;
    }
    for (int64_t i = 0; i < row_bytes; i++) {
        low = (low + rows[i]) % 65521;
        high = (high + low) % 65521;
    }
    CHECK(is_last && row_bytes == wanted && at == size - 4);
    CHECK(number(stream + size - 4) == (high << 16 | low));
}

static void read_file(int width, int height, int is_rgb)
{
    int64_t row = 1 + (is_rgb ? 3 * (int64_t)width : (width + 7) / 8);
    int64_t at = 8;
    int64_t size;
    int64_t all = 0;
    const unsigned char *header;
    const unsigned char *data;
    unsigned char *stream = malloc((size_t)length);

    row_bytes = 0;
    chunks = 0;
    rows = malloc((size_t)(row * height));
    CHECK(stream != NULL && rows != NULL && length > 8);
    CHECK(memcmp(bytes, "\x89PNG\r\n\x1A\n", 8) == 0);
    header = chunk(&at, "IHDR", &size);
    CHECK(header != NULL && size == 13 && number(header) == (uint32_t)width &&
          number(header + 4) == (uint32_t)height);
    CHECK(memcmp(header + 8, is_rgb ? "\10\2\0\0" : "\1\0\0\0", 5) == 0);
    while ((data = chunk(&at, "IDAT", &size)) != NULL) {
        memcpy(stream + all, data, (size_t)size);
        all += size;
    }
    CHECK(chunk(&at, "IEND", &size) != NULL && size == 0 && at == length);
    unpack(stream, all, row * height);
    free(stream);
}

static void write_file(int format, int width, int height, int stride, const void *pixels)
{
    tti_pieces file = {0};

    CHECK(tti_png_write(&file, format, width, height, stride, pixels) == 0);
    length = file.length;
    bytes = malloc((size_t)length);
    CHECK(bytes != NULL && tti_pieces_copy(&file, 0, (char *)bytes, length) == length);
    tti_pieces_free(&file);
    read_file(width, height, format == TT_PICTURE_RGB);
}

static void forget_file(void)
{
    free(bytes);
    free(rows);
}

static void check_bits(void)
{
    /* Ten pixels in a row, rubbish after them, and a byte that belongs to no row. */
    static const unsigned char pixels[] = {0xA5, 0x55, 0x11, 0x00, 0x95, 0x22};
    static const unsigned char wanted[] = {0, 0x5A, 0x80, 0, 0xFF, 0x40};

    for (int format = TT_PICTURE_BITS; format <= TT_PICTURE_PHOTO; format += 2) {
        write_file(format, 10, 2, 3, pixels);
        CHECK(row_bytes == 6 && memcmp(rows, wanted, 6) == 0);
        forget_file();
    }
    write_file(TT_PICTURE_BITS, 8, 1, 1, pixels);
    CHECK(row_bytes == 2 && rows[1] == 0x5A);
    forget_file();
}

/* Sizes around those of a block and of the part that is made at once. */
static void check_colours(int width, int height)
{
    size_t stride = (size_t)width + 3;
    uint32_t *pixels = malloc(stride * (size_t)height * sizeof *pixels);
    int64_t wrong = 0;
    int64_t size = (1 + 3 * (int64_t)width) * height;

    CHECK(pixels != NULL);
    if (pixels == NULL)
        return;
    for (size_t i = 0; i < stride * (size_t)height; i++)
        pixels[i] = (uint32_t)i * 2654435761u; /* the highest 8 bits mean nothing */
    write_file(TT_PICTURE_RGB, width, height, (int)stride * 4, pixels);
    for (int64_t y = 0; y < height; y++) {
        const unsigned char *row = rows + y * (1 + 3 * (int64_t)width);
        wrong += row[0] != 0;
        for (int64_t x = 0; x < width; x++) {
            const unsigned char *at = row + 1 + 3 * x;
            uint32_t pixel = pixels[(size_t)y * stride + (size_t)x] & 0xFFFFFF;
            wrong += ((uint32_t)at[0] << 16 | (uint32_t)at[1] << 8 | at[2]) != pixel;
        }
    }
    CHECK(wrong == 0 && chunks == 2 + (size + 65534) / 65535);
    free(pixels);
    forget_file();
}

/* The largest bytes, so that a sum that is divided too late would be wrong. */
static void check_white(void)
{
    enum { WIDTH = 30000 };
    uint32_t *pixels = malloc(WIDTH * sizeof *pixels);

    CHECK(pixels != NULL);
    if (pixels == NULL)
        return;
    for (int i = 0; i < WIDTH; i++)
        pixels[i] = 0xFFFFFF;
    write_file(TT_PICTURE_RGB, WIDTH, 1, WIDTH * 4, pixels);
    free(pixels);
    forget_file();
}

int main(void)
{
    check_bits();
    check_colours(1, 1);
    check_colours(1023, 2);
    check_colours(1024, 3);
    check_colours(1025, 70);
    check_colours(TTI_PICTURE_SIDE_MOST, 2);
    check_colours(1, TTI_PICTURE_SIDE_MOST);
    check_colours(4, 5041);    /* 65533 bytes */
    check_colours(1456, 15);   /* 65535, one block */
    check_colours(21845, 1);   /* 65536 */
    check_colours(1456, 30);   /* two of them */
    check_white();
    return CHECK_RESULT();
}
