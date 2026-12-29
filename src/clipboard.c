#include "clipboard.h"
#include "carrier.h"
#include "editor.h"
#include "event.h"
#include "field.h"
#include "input.h"
#include "item.h"

#include <stdlib.h>
#include <string.h>

static struct {
    char *bytes; /* NULL: we offer nothing */
    int length;
} offered[TTI_CLIPBOARDS];

/* One question at a time. The newest one counts. */
static struct {
    int item; /* a handle, or 0 */
    char *bytes;
    int length, room, most;
} question;

void tti_clipboard_offer(int which, const char *bytes, int length)
{
    char *copy = malloc((size_t)length + 1);

    if (copy == NULL)
        return; /* the old one stays */
    memcpy(copy, bytes, (size_t)length);
    copy[length] = '\0';
    free(offered[which].bytes);
    offered[which].bytes = copy;
    offered[which].length = length;
    if (tti_server->own(which) != 0)
        tti_clipboard_lost(which);
}

const char *tti_clipboard_text(int which, int *length)
{
    *length = offered[which].length;
    return offered[which].bytes;
}

void tti_clipboard_lost(int which)
{
    free(offered[which].bytes);
    offered[which].bytes = NULL;
}

void tti_clipboard_forget_question(void)
{
    if (question.bytes != NULL) /* it may be a password */
        tti_editor_wipe(question.bytes, question.room);
    free(question.bytes);
    memset(&question, 0, sizeof question);
}

void tti_clipboard_stop(void)
{
    tti_clipboard_forget_question();
    for (int i = 0; i < TTI_CLIPBOARDS; i++)
        tti_clipboard_lost(i);
}

void tti_clipboard_ask(int which, int item)
{
    tti_clipboard_forget_question();
    question.item = tti_item_handle(item);
    question.most = tti_items[item].field->editor.most;
    if (offered[which].bytes != NULL) {
        tti_clipboard_part(offered[which].bytes, offered[which].length);
        tti_clipboard_end(1);
    } else if (tti_server->ask(which, tti_items[item].window) != 0) {
        tti_clipboard_forget_question();
    }
}

int tti_clipboard_part(const char *bytes, int length)
{
    if (question.item == 0)
        return 0;
    /* What is more than the field can hold is not even read. */
    if (length > question.most - question.length)
        length = question.most - question.length;
    if (length > question.room - question.length) {
        int room = question.length + length > 4096 ? 2 * (question.length + length) : 4096;
        char *larger = malloc((size_t)room); /* realloc() would leave the old bytes behind */
        if (larger == NULL) {
            tti_clipboard_forget_question();
            return 0;
        }
        if (question.length > 0)
            memcpy(larger, question.bytes, (size_t)question.length);
        if (question.bytes != NULL)
            tti_editor_wipe(question.bytes, question.room);
        free(question.bytes);
        question.bytes = larger;
        question.room = room;
    }
    if (length > 0)
        memcpy(question.bytes + question.length, bytes, (size_t)length);
    question.length += length;
    return question.length < question.most;
}

void tti_clipboard_end(int is_complete)
{
    int item = question.item == 0 ? -1 : tti_item_find(question.item);
    char *bytes = question.bytes;
    int length = question.length;
    int room = question.room;

    question.bytes = NULL;
    tti_clipboard_forget_question();
    if (is_complete && item >= 0 && length > 0 && tti_input_has_focus(item))
        tti_field_paste(item, bytes, length);
    if (bytes != NULL)
        tti_editor_wipe(bytes, room);
    free(bytes);
}
