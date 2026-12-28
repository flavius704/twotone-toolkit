#include "engine.h"

#include <string.h>

#define LIMIT UINT64_C(1000000000000) /* 10^12: the first number with 13 digits */

enum { DIGITS_MOST = 12, PLACES_MOST = 11 };

/* high * 10^12 + low, both below 10^12. Enough for every exact result. */
typedef struct {
    uint64_t high, low;
} wide;

static wide times_ten(wide w)
{
    uint64_t low = w.low * 10;

    w.high = w.high * 10 + low / LIMIT;
    w.low = low % LIMIT;
    return w;
}

/* Returns the digit that falls off. */
static int divide_by_ten(wide *w)
{
    uint64_t low = w->high % 10 * LIMIT + w->low;

    w->high /= 10;
    w->low = low / 10;
    return (int)(low % 10);
}

static int is_less(wide a, wide b) { return a.high < b.high || (a.high == b.high && a.low < b.low); }

static wide sum(wide a, wide b)
{
    a.low += b.low;
    a.high += b.high + a.low / LIMIT;
    a.low %= LIMIT;
    return a;
}

/* a - b, for a not less than b. */
static wide difference(wide a, wide b)
{
    if (a.low < b.low) {
        a.low += LIMIT;
        a.high--;
    }
    a.low -= b.low;
    a.high -= b.high;
    return a;
}

/* Rounds an exact result once, half away from zero, to what the display can
 * show. Returns 0 if it is too large. */
static int rounded(wide w, int places, int negative, decimal *result)
{
    int dropped = 0;

    while (places > PLACES_MOST || w.high > 0) {
        if (places == 0)
            return 0;
        dropped = divide_by_ten(&w);
        places--;
    }
    if (dropped >= 5)
        w.low++;
    if (w.low == LIMIT) { /* 9.99... became 10 */
        if (places == 0)
            return 0;
        w.low /= 10;
        places--;
    }
    while (places > 0 && w.low % 10 == 0) {
        w.low /= 10;
        places--;
    }
    result->digits = w.low;
    result->places = places;
    result->negative = negative && w.low != 0;
    return 1;
}

static int add(decimal a, decimal b, decimal *result)
{
    wide x = {0, a.digits};
    wide y = {0, b.digits};
    int places = a.places > b.places ? a.places : b.places;

    for (int i = a.places; i < places; i++)
        x = times_ten(x);
    for (int i = b.places; i < places; i++)
        y = times_ten(y);
    if (a.negative == b.negative)
        return rounded(sum(x, y), places, a.negative, result);
    if (is_less(x, y))
        return rounded(difference(y, x), places, b.negative, result);
    return rounded(difference(x, y), places, a.negative, result);
}

static int multiply(decimal a, decimal b, decimal *result)
{
    /* In halves of 6 digits, so that no product is larger than 64 bits. */
    uint64_t half = 1000000;
    uint64_t a_high = a.digits / half;
    uint64_t a_low = a.digits % half;
    uint64_t b_high = b.digits / half;
    uint64_t b_low = b.digits % half;
    uint64_t middle = a_high * b_low + a_low * b_high;
    uint64_t low = middle % half * half + a_low * b_low;
    wide product = {a_high * b_high + middle / half + low / LIMIT, low % LIMIT};

    return rounded(product, a.places + b.places, a.negative != b.negative, result);
}

/* Long division, digit by digit. It makes one place more than can be shown.
 * That one decides about rounding; what comes after it cannot matter. */
static int divide(decimal a, decimal b, decimal *result)
{
    int places = PLACES_MOST + 1;
    int zeros = places + b.places - a.places; /* never negative */
    uint64_t rest = 0;
    uint64_t unit = LIMIT / 10;
    wide quotient = {0, 0};

    if (b.digits == 0)
        return 0;
    for (int i = 0; i < DIGITS_MOST + zeros; i++) {
        int digit = 0;
        if (i < DIGITS_MOST) {
            digit = (int)(a.digits / unit % 10);
            unit = unit > 1 ? unit / 10 : 1;
        }
        rest = rest * 10 + (uint64_t)digit;
        quotient = times_ten(quotient);
        quotient.low += rest / b.digits; /* one digit; the last one is 0 now */
        rest %= b.digits;
        if (quotient.high >= LIMIT)
            return 0;
    }
    return rounded(quotient, places, a.negative != b.negative, result);
}

static void calculate(calculator *c, char operation, decimal operand)
{
    decimal total = c->total;
    int good = 0;

    switch (operation) {
    case '-':
        operand.negative = !operand.negative;
        good = add(total, operand, &c->total);
        break;
    case '+': good = add(total, operand, &c->total); break;
    case '*': good = multiply(total, operand, &c->total); break;
    case '/': good = divide(total, operand, &c->total); break;
    default: break;
    }
    if (!good)
        c->error = 1;
}

/* Digits that the display would need, with the 0 before the point. */
static int length_of(const decimal *number)
{
    int length = 1;

    for (uint64_t rest = number->digits / 10; rest > 0; rest /= 10)
        length++;
    return length > number->places ? length : number->places + 1;
}

static void start_typing(calculator *c)
{
    if (c->has_operand && c->typing)
        return;
    memset(&c->operand, 0, sizeof c->operand);
    c->has_operand = c->typing = 1;
    c->has_point = 0;
}

static void type_digit(calculator *c, int digit)
{
    start_typing(c);
    /* A 0 that stands alone is replaced, so it takes no room. */
    if ((c->operand.digits != 0 || c->has_point) && length_of(&c->operand) >= DIGITS_MOST)
        return;
    c->operand.digits = c->operand.digits * 10 + (uint64_t)digit;
    c->operand.places += c->has_point;
}

static void take_back(calculator *c)
{
    if (!c->has_operand || !c->typing)
        return; /* results cannot be taken back */
    if (c->has_point && c->operand.places == 0) {
        c->has_point = 0;
        return;
    }
    c->operand.digits /= 10;
    c->operand.places -= c->has_point;
    if (c->operand.digits == 0)
        c->operand.negative = 0;
}

static void change_sign(calculator *c)
{
    if (!c->has_operand) {
        /* The number on the display becomes the operand. */
        c->operand = c->total;
        c->has_operand = 1;
        c->typing = 0;
    }
    if (c->operand.digits != 0)
        c->operand.negative = !c->operand.negative;
}

/* The operand has been typed: it is used now. */
static void drop_zeros(decimal *number)
{
    while (number->places > 0 && number->digits % 10 == 0) {
        number->digits /= 10;
        number->places--;
    }
}

static void choose_operation(calculator *c, char operation)
{
    if (c->has_operand) {
        drop_zeros(&c->operand);
        if (c->operation != 0)
            calculate(c, c->operation, c->operand);
        else
            c->total = c->operand;
    }
    c->has_operand = 0;
    c->operation = operation;
}

static void equals(calculator *c)
{
    if (c->has_operand)
        drop_zeros(&c->operand);
    if (c->operation != 0) {
        /* "2 + =" uses the 2 twice. */
        c->last_operand = c->has_operand ? c->operand : c->total;
        c->last_operation = c->operation;
    } else if (c->has_operand) {
        c->total = c->operand;
    }
    if (c->last_operation != 0)
        calculate(c, c->last_operation, c->last_operand);
    c->has_operand = 0;
    c->operation = 0;
}

void calculator_key(calculator *c, char key)
{
    if (key == 'C') {
        memset(c, 0, sizeof *c);
        return;
    }
    if (c->error)
        return;
    if (key >= '0' && key <= '9') {
        type_digit(c, key - '0');
        return;
    }
    switch (key) {
    case '.':
        start_typing(c);
        if (length_of(&c->operand) < DIGITS_MOST)
            c->has_point = 1;
        break;
    case '<': take_back(c); break;
    case '~': change_sign(c); break;
    case '=': equals(c); break;
    case '+':
    case '-':
    case '*':
    case '/': choose_operation(c, key); break;
    default: break;
    }
}

void calculator_display(const calculator *c, char *text)
{
    const decimal *number = c->has_operand ? &c->operand : &c->total;
    int point = number->places > 0 || (c->has_operand && c->typing && c->has_point);
    int size = (number->negative ? 1 : 0) + length_of(number) + point;
    uint64_t rest = number->digits;

    if (c->error) {
        strcpy(text, "Error");
        return;
    }
    /* From the last digit to the first. */
    text[size] = '\0';
    for (int written = 0; size > 0; written++) {
        if (point && written == number->places)
            text[--size] = '.';
        if (number->negative && size == 1) {
            text[--size] = '-';
            break;
        }
        text[--size] = (char)('0' + rest % 10);
        rest /= 10;
    }
}
