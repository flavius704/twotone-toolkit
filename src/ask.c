#include "ask.h"
#include "chooser.h"
#include "event.h"
#include "font_chooser.h"
#include "input.h"
#include "item.h"
#include "look.h"
#include "print.h"
#include "system_font.h"
#include "toolkit.h"
#include "window.h"

#include <string.h>

enum { NOTHING, MESSAGE, LINE, FILE_CHOOSER, FONT_CHOOSER, PRINT };
enum { ANSWERS_MOST = 3 };

/* One for each place in tti_windows. */
static struct {
    int kind;
    int buttons[ANSWERS_MOST]; /* handles; of a line, Cancel and OK */
    int count;
    int field;
    int is_answered; /* and closes when the program waits again */
    tti_chooser *chooser;
    tti_font_chooser *fonts;
    tti_print *print;
} questions[TTI_WINDOWS_MOST];
static int answered_count;

/* ---- Making them ---- */

/* The buttons stand at the right. The last one has the keyboard, or belongs to Enter. */
static int add_buttons(int question, int dialog, const char *const *texts, int count)
{
    int grid = tt_grid(dialog, count + 1);
    int result = tt_weight(tt_label(grid, ""), 1, 0);

    questions[question].count = count;
    for (int i = 0; i < count && result >= 0; i++) {
        result = tt_button(grid, texts[i]);
        questions[question].buttons[i] = result;
        if (result > 0) /* the others keep their size, too */
            result = tt_weight(result, 0, 0) < 0 ? TT_ERROR_MEMORY : result;
    }
    return result;
}

/* After an error, the unfinished dialog goes. */
static int finish(int dialog, int result)
{
    if (result >= 0)
        result = tt_show(dialog);
    if (result >= 0)
        return dialog;
    tt_close(dialog);
    return result;
}

static int is_text(const char *text, int most)
{
    return tti_text_acceptable(text, most) && text[0] != '\0';
}

int tt_ask(int window, const char *title, const char *text, const char *first,
           const char *second, const char *third)
{
    const char *answers[ANSWERS_MOST] = {first, second, third};
    int count = 0;
    int dialog;
    int question;
    int grid;
    int sign;
    int result;

    while (count < ANSWERS_MOST && answers[count] != NULL)
        count++;
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(text, TTI_TEXT_MOST) || count == 0 ||
        (second == NULL && third != NULL))
        return TT_ERROR_VALUE;
    for (int i = 0; i < count; i++)
        if (!is_text(answers[i], TTI_TITLE_MOST))
            return TT_ERROR_VALUE;
    dialog = tt_dialog(window, title);
    if (dialog < 0)
        return dialog;
    question = tti_window_find(dialog);
    questions[question].kind = MESSAGE;
    grid = tt_grid(dialog, 2);
    sign = tti_handle_or_error(tti_add(TTI_SIGN, tti_find(grid), "!"));
    result = tt_weight(sign, 0, 0);
    if (result >= 0)
        result = tt_weight(tt_label(grid, text), 1, 1);
    if (result >= 0)
        result = add_buttons(question, dialog, answers, count);
    if (result >= 0)
        result = tt_set_focus(questions[question].buttons[count - 1]);
    return finish(dialog, result);
}

int tt_ask_line(int window, const char *title, const char *text)
{
    static const char *const buttons[] = {"Cancel", "OK"};
    enum { WIDTH = 400 };
    int dialog = tt_dialog(window, title);
    int question;
    int result;

    if (dialog < 0)
        return dialog;
    question = tti_window_find(dialog);
    questions[question].kind = LINE;
    questions[question].field = result = tt_field(dialog, text);
    if (result >= 0)
        result = tt_set_size(questions[question].field, WIDTH, 0);
    if (result >= 0)
        result = add_buttons(question, dialog, buttons, 2);
    if (result >= 0)
        result = tt_set_key(questions[question].buttons[1], TT_KEY_ENTER, 0);
    if (result >= 0)
        result = tt_set_focus(questions[question].field);
    return finish(dialog, result);
}

int tt_ask_file(int window, int what, const char *title, const char *start, const char *filters)
{
    tti_chooser *chooser;
    int question;
    int error;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (what < TT_FILE_OPEN || what > TT_FILE_FOLDER ||
        (start != NULL && !tti_text_acceptable(start, TTI_TEXT_MOST)) ||
        (filters != NULL && !tti_text_acceptable(filters, TTI_TEXT_MOST)))
        return TT_ERROR_VALUE;
    error = tti_chooser_open(&chooser, window, what, title, start, filters);
    if (error != 0)
        return error;
    question = tti_window_find(tti_chooser_dialog(chooser));
    questions[question].kind = FILE_CHOOSER;
    questions[question].chooser = chooser;
    return tti_chooser_dialog(chooser);
}

int tt_ask_font(int window, const char *title, const char *name, int size, int flags)
{
    tti_font_chooser *chooser;
    int question;
    int error;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(name, TTI_TITLE_MOST) || size < TTI_SYSTEM_FONT_LEAST ||
        size > TTI_SYSTEM_FONT_MOST || (flags & ~TT_FONT_SAME_WIDTH) != 0)
        return TT_ERROR_VALUE;
    error = tti_font_chooser_open(&chooser, window, title, name, size, flags);
    if (error != 0)
        return error;
    question = tti_window_find(tti_font_chooser_dialog(chooser));
    questions[question].kind = FONT_CHOOSER;
    questions[question].fonts = chooser;
    return tti_font_chooser_dialog(chooser);
}

int tti_ask_print(int window, const char *name, int flags)
{
    tti_print *print;
    int question;
    int error = tti_print_open(&print, window, name, flags);

    if (error != 0)
        return error;
    question = tti_window_find(tti_print_dialog(print));
    questions[question].kind = PRINT;
    questions[question].print = print;
    return tti_print_dialog(print);
}

tti_print *tti_ask_find_print(int handle)
{
    int question = tti_server == NULL ? -1 : tti_window_find(handle);

    return question < 0 ? NULL : questions[question].print;
}

int tti_ask_go_on(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (questions[i].print != NULL && !questions[i].is_answered &&
            tti_print_go_on(questions[i].print))
            return 1;
    return 0;
}

int tt_add_place(const char *path)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(path, TTI_TEXT_MOST) || path[0] != '/')
        return TT_ERROR_VALUE;
    return tti_chooser_add_place(path);
}

/* ---- The answers ---- */

int tt_answer(int handle, char *buffer, int size)
{
    int question = tti_window_find(handle);

    if (question < 0)
        return question;
    if (questions[question].kind == LINE)
        return tt_text(questions[question].field, buffer, size);
    if (questions[question].kind == FILE_CHOOSER)
        return tti_give_text(tti_chooser_path(questions[question].chooser), buffer, size);
    if (questions[question].kind == FONT_CHOOSER)
        return tti_give_text(tti_font_chooser_name(questions[question].fonts), buffer, size);
    if (questions[question].kind == PRINT)
        return tti_give_text(tti_print_words(questions[question].print), buffer, size);
    return TT_ERROR_HANDLE;
}

/* What it has asked itself, or 0. The answer to that is not for the program. */
static int own_question(int question)
{
    if (questions[question].kind == FILE_CHOOSER)
        return tti_chooser_message(questions[question].chooser);
    return questions[question].kind == PRINT ? tti_print_question(questions[question].print) : 0;
}

/* The question that this event belongs to, or -1. */
static int question_of(const tt_event *event)
{
    int window = event->window == 0 ? -1 : tti_window_find(event->window);

    if (event->type == TT_EVENT_DESCRIPTOR) {
        for (int i = 0; i < TTI_WINDOWS_MOST; i++)
            if ((questions[i].kind == FILE_CHOOSER &&
                 tti_chooser_reads(questions[i].chooser, event->fd)) ||
                (questions[i].kind == FONT_CHOOSER &&
                 tti_font_chooser_reads(questions[i].fonts, event->fd)))
                return i;
        return -1;
    }
    if (window < 0 || questions[window].kind == NOTHING)
        return -1;
    /* A program can ask something above a question. Then the answer is for the program. */
    if (event->type == TT_EVENT_ANSWER && own_question(window) != event->item)
        return -1;
    return window;
}

/* Which answer it is: 0 if there is none, -1 if the event says nothing. */
static int answer_in(int question, const tt_event *event)
{
    if (questions[question].kind == FILE_CHOOSER) {
        int result = tti_chooser_event(questions[question].chooser, event);
        return result == TTI_NOT_YET ? -1 : result == TTI_CHOSEN_ONE;
    }
    if (questions[question].kind == FONT_CHOOSER)
        return tti_font_chooser_event(questions[question].fonts, event);
    if (questions[question].kind == PRINT) { /* it says itself when it is over */
        tti_print_event(questions[question].print, event);
        return -1;
    }
    if (event->type == TT_EVENT_CLOSE)
        return 0;
    if (event->type != TT_EVENT_PRESS)
        return -1;
    for (int i = 0; i < questions[question].count; i++)
        if (event->item == questions[question].buttons[i])
            return questions[question].kind == LINE ? i : i + 1;
    return -1;
}

int tti_ask_event(tt_event *event)
{
    int question;

    /* The program may have a key that stops something. That works at any time. It does not
     * know what our own windows have asked. */
    if (event->type == TT_EVENT_KEY) {
        question = event->window == 0 ? -1 : tti_window_find(event->window);
        if (question >= 0 && questions[question].kind == FONT_CHOOSER &&
            tti_font_chooser_key(questions[question].fonts, event))
            return 0;
        for (int round = 0; round < 2; round++) /* a message above the chooser of a print */
            for (int i = 0; i < TTI_WINDOWS_MOST; i++)
                if (event->window != 0 && own_question(i) == event->window)
                    event->window = tti_item_handle(tti_windows[i].item);
        return 1;
    }
    if (event->type == TT_EVENT_PRINTED) {
        question = tti_window_find(event->item);
        if (question >= 0) {
            questions[question].is_answered = 1;
            answered_count++;
        }
        return 1;
    }
    /* What the file chooser has asked is answered to the file chooser. */
    while ((question = question_of(event)) >= 0) {
        int answer = answer_in(question, event);
        if (answer < 0)
            return 0;
        questions[question].is_answered = 1;
        answered_count++;
        *event = (tt_event){
            .type = TT_EVENT_ANSWER,
            .window = tti_item_handle(tti_windows[tti_windows[question].owner].item),
            .item = tti_item_handle(tti_windows[question].item),
            .value = answer,
            /* The file chooser had to look at the file first, for however long. */
            .age = event->type == TT_EVENT_DESCRIPTOR ? -1 : event->age,
        };
    }
    return 1;
}

void tti_ask_tidy(void)
{
    if (answered_count == 0)
        return;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (questions[i].is_answered)
            tti_window_close(i);
}

void tti_ask_forget(int window)
{
    tti_chooser *chooser = questions[window].chooser;
    tti_font_chooser *fonts = questions[window].fonts;
    tti_print *print = questions[window].print;

    answered_count -= questions[window].is_answered;
    memset(&questions[window], 0, sizeof questions[window]);
    if (chooser != NULL)
        tti_chooser_free(chooser);
    if (fonts != NULL)
        tti_font_chooser_free(fonts);
    if (print != NULL) {
        tti_print_free(print);
        /* They name the window that it belongs to, and that one stays. */
        tti_event_forget(0, tti_item_handle(tti_windows[window].item));
    }
}

/* The carriers call it. */
void tti_window_focused(int window)
{
    if (tti_input_keyboard_came(window) && questions[window].kind == FILE_CHOOSER)
        tti_chooser_focused(questions[window].chooser);
}

void tti_ask_stop(void)
{
    tti_chooser_stop();
    tti_print_stop();
}
