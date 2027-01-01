/* From the public specifications: PNG (W3C), and RFC 1950 and 1951 for what is inside.
 *
 * The file is not compressed: its format allows blocks that are stored as they are. So no other
 * library is needed, and copying does not take long. The price is memory, 3 bytes for each pixel
 * of a picture in colours, until something else is copied. */
#include "png.h"
#include "twotone.h"

#include <string.h>

enum {
    SIGNATURE = 8,
    CHUNK_EXTRA = 12, /* length, name and sum */
    HEADER = 13,
    BLOCK_MOST = 65535,
    BLOCK_EXTRA = 5,
    STREAM_EXTRA = 2 + 4, /* what begins and ends all blocks together */
    PART = 3072           /* bytes that are made at once: whole pixels, and see add_up() */
};

typedef struct {
    unsigned char *at;    /* where the next byte goes */
    unsigned char *chunk; /* where this one began */
    int64_t left;         /* bytes that are still to come, after this block */
    int room;             /* in this block */
    uint32_t low, high;   /* the sum of all bytes, Adler-32 */
} png_writer;

static unsigned char *put_number(unsigned char *at, uint32_t number)
{
    for (int i = 0; i < 4; i++)
        at[i] = (unsigned char)(number >> (24 - 8 * i));
    return at + 4;
}

static uint32_t sums[256]; /* what each byte does to the sum of a chunk */

static void fill_sums(void)
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t sum = i;
        for (int bit = 0; bit < 8; bit++)
            sum = (sum & 1) != 0 ? 0xEDB88320 ^ (sum >> 1) : sum >> 1;
        sums[i] = sum;
    }
}

static unsigned char *begin_chunk(unsigned char *at, const char *name)
{
    memcpy(at + 4, name, 4);
    return at + 8;
}

/* Now its length is known, and its sum, CRC-32. Returns where the next one begins. */
static unsigned char *end_chunk(unsigned char *chunk, unsigned char *end)
{
    uint32_t sum = 0xFFFFFFFF;

    put_number(chunk, (uint32_t)(end - chunk - 8));
    for (const unsigned char *at = chunk + 4; at < end; at++)
        sum = sums[(sum ^ *at) & 0xFF] ^ (sum >> 8);
    return put_number(end, ~sum);
}

/* One block in one chunk. */
static void begin_block(png_writer *png, int is_first)
{
    png->room = png->left > BLOCK_MOST ? BLOCK_MOST : (int)png->left;
    png->left -= png->room;
    png->chunk = png->at;
    png->at = begin_chunk(png->at, "IDAT");
    if (is_first) { /* a window of 32 KB, and the least effort */
        *png->at++ = 0x78;
        *png->at++ = 0x01;
    }
    *png->at++ = png->left == 0; /* the last one */
    *png->at++ = (unsigned char)png->room;
    *png->at++ = (unsigned char)(png->room >> 8);
    *png->at++ = (unsigned char)~png->room;
    *png->at++ = (unsigned char)(~png->room >> 8);
}

static void end_block(png_writer *png)
{
    if (png->left == 0)
        png->at = put_number(png->at, png->high << 16 | png->low);
    png->at = end_chunk(png->chunk, png->at);
}

/* At most PART bytes: for so many, no number here gets too large before it is divided. */
static void add_up(png_writer *png, const unsigned char *bytes, int count)
{
    for (int i = 0; i < count; i++) {
        png->low += bytes[i];
        png->high += png->low;
    }
    png->low %= 65521;
    png->high %= 65521;
}

static void put_bytes(png_writer *png, const unsigned char *bytes, int count)
{
    add_up(png, bytes, count);
    while (count > 0) {
        int now = count < png->room ? count : png->room;
        memcpy(png->at, bytes, (size_t)now);
        png->at += now;
        png->room -= now;
        bytes += now;
        count -= now;
        if (png->room == 0) {
            end_block(png);
            if (png->left > 0)
                begin_block(png, 0);
        }
    }
}

/* In the file, 1 is white. What is left of the last byte has to be something: 0. */
static void put_bits(png_writer *png, const unsigned char *from, int width)
{
    unsigned char part[PART];
    int row = (width + 7) / 8;

    for (int done = 0; done < row; done += PART) {
        int count = row - done < PART ? row - done : PART;
        for (int i = 0; i < count; i++)
            part[i] = (unsigned char)~from[done + i];
        if (done + count == row)
            part[count - 1] &= (unsigned char)(0xFF << (row * 8 - width));
        put_bytes(png, part, count);
    }
}

static void put_colours(png_writer *png, const unsigned char *from, int width)
{
    unsigned char part[PART];
    int count = 0;

    for (int x = 0; x < width; x++) {
        uint32_t pixel;
        memcpy(&pixel, from + 4 * (size_t)x, sizeof pixel);
        part[count++] = (unsigned char)(pixel >> 16);
        part[count++] = (unsigned char)(pixel >> 8);
        part[count++] = (unsigned char)pixel;
        if (count == PART || x == width - 1) {
            put_bytes(png, part, count);
            count = 0;
        }
    }
}

static unsigned char *put_header(unsigned char *at, int is_rgb, int width, int height)
{
    unsigned char *to;

    memcpy(at, "\x89PNG\r\n\x1A\n", SIGNATURE);
    at += SIGNATURE;
    to = put_number(put_number(begin_chunk(at, "IHDR"), (uint32_t)width), (uint32_t)height);
    *to++ = is_rgb ? 8 : 1; /* bits for each of the colours, or for black and white */
    *to++ = is_rgb ? 2 : 0;
    memset(to, 0, 3); /* the only method to compress, no filters, all rows in their order */
    return end_chunk(at, to + 3);
}

int tti_png_write(tti_pieces *to, int format, int width, int height, int stride,
                  const unsigned char *pixels)
{
    int is_rgb = format == TT_PICTURE_RGB;
    int64_t row = is_rgb ? 3 * (int64_t)width : ((int64_t)width + 7) / 8;
    int64_t length = (1 + row) * height;
    int64_t blocks = (length + BLOCK_MOST - 1) / BLOCK_MOST;
    int64_t size = SIGNATURE + CHUNK_EXTRA + HEADER + blocks * (CHUNK_EXTRA + BLOCK_EXTRA) +
                   STREAM_EXTRA + length + CHUNK_EXTRA;
    tti_block *block = tti_block_new(size);
    png_writer png = {.left = length, .low = 1};
    int error;

    if (block == NULL)
        return TT_ERROR_MEMORY;
    fill_sums();
    png.at = put_header((unsigned char *)block->bytes, is_rgb, width, height);
    begin_block(&png, 1);
    for (int y = 0; y < height; y++) {
        const unsigned char *from = pixels + (size_t)y * (size_t)stride;
        put_bytes(&png, (const unsigned char *)"", 1); /* this row has no filter */
        if (is_rgb)
            put_colours(&png, from, width);
        else
            put_bits(&png, from, width);
    }
    end_chunk(png.at, begin_chunk(png.at, "IEND"));
    block->used = size;
    error = tti_pieces_add(to, block, block->bytes, size);
    tti_block_leave(block);
    return error;
}
