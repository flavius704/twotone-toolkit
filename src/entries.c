#include "entries.h"
#include "font.h"
#include "twotone.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

int tti_entries_add(tti_entries *entries, const char *text)
{
    size_t length = strlen(text) + 1;
    int width;

    if (entries->count == TTI_ENTRIES_MOST || length > (size_t)(INT_MAX / 2 - entries->used))
        return TT_ERROR_FULL;
    if (entries->count == entries->room) {
        int room = entries->room == 0 ? 8 : entries->room * 2;
        tti_entry *larger = realloc(entries->table, (size_t)room * sizeof *larger);
        if (larger == NULL)
            return TT_ERROR_MEMORY;
        entries->table = larger;
        entries->room = room;
    }
    if (length > (size_t)(entries->size - entries->used)) {
        int size = 2 * (entries->used + (int)length);
        char *larger = realloc(entries->bytes, (size_t)size);
        if (larger == NULL)
            return TT_ERROR_MEMORY;
        entries->bytes = larger;
        entries->size = size;
    }
    memcpy(entries->bytes + entries->used, text, length);
    entries->table[entries->count] = (tti_entry){entries->used, 0};
    entries->used += (int)length;
    width = tti_text_width(&tti_font_normal, text);
    if (width > entries->widest)
        entries->widest = width;
    return entries->count++;
}

const char *tti_entries_text(const tti_entries *entries, int number)
{
    return entries->bytes + entries->table[number].start;
}

void tti_entries_clear(tti_entries *entries)
{
    entries->count = entries->used = entries->widest = 0;
}

void tti_entries_free(tti_entries *entries)
{
    if (entries == NULL)
        return;
    free(entries->table);
    free(entries->bytes);
    free(entries);
}
