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
    tti_pieces content; /* empty: we offer nothing, or it is only promised */
    int is_picture;
    int is_promised;
} offered[TTI_CLIPBOARDS];

/* One question at a time. The newest one counts. If the user goes on to another field, it is
 * forgotten: a late answer would surprise. The field itself need not have the focus, because
 * a button of the program can paste into it. */
static struct {
    int item; /* a handle, or 0 */
    int64_t most;
    tti_pieces text;
} question;

/* What is small is copied, or it could keep a large text in the memory. */
enum { SMALL = 65536 };

int tti_clipboard_give(int which, tti_pieces *content, int is_picture)
{
    int error;

    tti_clipboard_lost(which);
    offered[which].content = *content;
    offered[which].is_picture = is_picture;
    memset(content, 0, sizeof *content);
    error = tti_server->own(which);
    if (error != 0)
        tti_clipboard_lost(which);
    return error;
}

int tti_clipboard_promise(void)
{
    int error;

    /* One that we replace ourselves is no news, and older news is not true any more. */
    offered[TTI_CLIPBOARD].is_promised = 0;
    tti_event_forget(TT_EVENT_OFFER_OVER, 0);
    tti_clipboard_lost(TTI_CLIPBOARD);
    offered[TTI_CLIPBOARD].is_picture = offered[TTI_CLIPBOARD].is_promised = 1;
    error = tti_server->own(TTI_CLIPBOARD);
    if (error != 0) {
        offered[TTI_CLIPBOARD].is_promised = 0;
        tti_clipboard_lost(TTI_CLIPBOARD);
    }
    return error;
}

void tti_clipboard_offer(int which, const tti_pieces *text, int64_t from, int64_t to)
{
    tti_pieces part = {0};
    int error;

    if (to - from <= SMALL)
        error = tti_pieces_append(&part, tti_pieces_view(text, from, (int)(to - from)),
                                  to - from);
    else
        error = tti_pieces_part(text, from, to, &part);
    if (error == 0) /* or the old one stays */
        tti_clipboard_give(which, &part, 0);
    tti_pieces_free(&part); /* the clipboard has taken it, or it is half done */
}

const tti_pieces *tti_clipboard_content(int which)
{
    return offered[which].content.length == 0 ? NULL : &offered[which].content;
}

int tti_clipboard_is_picture(int which) { return offered[which].is_picture; }

int tti_clipboard_is_promised(int which) { return offered[which].is_promised; }

void tti_clipboard_lost(int which)
{
    tt_event over = {.type = TT_EVENT_OFFER_OVER};

    if (offered[which].is_promised)
        tti_event_add(&over);
    tti_pieces_free(&offered[which].content);
    offered[which].is_picture = offered[which].is_promised = 0;
}

void tti_clipboard_forget_question(void)
{
    if (question.item == 0)
        return;
    tti_pieces_forget(&question.text); /* it may be a password */
    memset(&question, 0, sizeof question);
}

void tti_clipboard_stop(void)
{
    tti_clipboard_forget_question();
    for (int i = 0; i < TTI_CLIPBOARDS; i++)
        tti_clipboard_lost(i);
}

/* The text belongs to the question no longer when it is given to the field: what a text area
 * takes stays in it. */
static void answer(int item, tti_pieces *text, int is_ours)
{
    int is_kept = is_ours || tti_items[item].kind == TTI_AREA;

    if (text->length > 0)
        tti_field_paste(item, text);
    if (is_kept)
        tti_pieces_free(text);
    else
        tti_pieces_forget(text);
}

void tti_clipboard_ask(int which, int item)
{
    const tti_pieces *ours = tti_clipboard_content(which);

    tti_clipboard_forget_question();
    if (offered[which].is_picture)
        return; /* like one of another program: no field takes it */
    if (ours != NULL) {
        tti_pieces copy = {0};
        int error = tti_pieces_part(ours, 0, ours->length, &copy);
        if (error == 0)
            answer(item, &copy, 1);
        else
            tti_field_paste_failed(item, error);
        return;
    }
    question.item = tti_item_handle(item);
    question.most = tti_field_paste_most(item);
    if (tti_server->ask(which, tti_items[item].window) != 0)
        tti_clipboard_forget_question();
}

int tti_clipboard_part(const char *bytes, int length)
{
    int error;

    if (question.item == 0)
        return 0;
    error = length > question.most - question.text.length
                ? TT_ERROR_FULL
                : tti_pieces_append(&question.text, bytes, length);
    if (error != 0) {
        int item = tti_item_find(question.item);
        tti_clipboard_forget_question();
        if (item >= 0)
            tti_field_paste_failed(item, error);
    }
    return error == 0;
}

void tti_clipboard_end(int is_complete)
{
    int item = question.item == 0 ? -1 : tti_item_find(question.item);
    tti_pieces text = question.text;

    if (question.item == 0)
        return;
    memset(&question, 0, sizeof question);
    if (is_complete && item >= 0)
        answer(item, &text, 0);
    else
        tti_pieces_forget(&text);
}
