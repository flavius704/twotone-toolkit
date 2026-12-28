/* The inside of TwoTone Calculator: a pocket calculator with decimal numbers.
 * It knows no windows. Only integers are used. */
#ifndef ENGINE_H
#define ENGINE_H

#include <stdint.h>

/* digits / 10^places. digits is below 10^12, places is 0 to 11. Zero is never
 * negative. Results have no zeros at the end. */
typedef struct {
    uint64_t digits;
    int places;
    int negative;
} decimal;

typedef struct {
    decimal total;   /* the result so far */
    decimal operand; /* the number being typed */
    int has_operand; /* 0: the display shows the total */
    int typing;      /* the operand can still be changed digit by digit */
    int has_point;   /* a point was typed */
    char operation;  /* waiting for its second number, or 0 */
    char last_operation; /* for pressing = again, or 0 */
    decimal last_operand;
    int error;
} calculator;

enum { DISPLAY_SIZE = 16 }; /* "-0.00000000001" and the zero byte */

/* Start with a structure of zeros. Keys: 0 to 9 . + - * / = C, ~ for +/- and
 * < for the arrow. Others do nothing. */
void calculator_key(calculator *c, char key);
void calculator_display(const calculator *c, char *text);

#endif
