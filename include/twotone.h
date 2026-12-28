/* TwoTone Application Toolkit: the public interface.
 *
 * Only int, const char * and pointers to plain structures cross this border.
 * Windows and items are numbers greater than 0. Errors are negative numbers.
 */
#ifndef TWOTONE_H
#define TWOTONE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__)
#define TT_PUBLIC __attribute__((visibility("default")))
#else
#define TT_PUBLIC
#endif

#define TT_API_1 1

enum {
    TT_ERROR_NOT_STARTED = -1,   /* tt_init() was not called, or failed */
    TT_ERROR_VERSION = -2,       /* this library does not know that api_version */
    TT_ERROR_NO_SERVER = -3,     /* no X or Wayland server could be reached */
    TT_ERROR_SERVER_LOST = -4,   /* the connection to the server broke */
    TT_ERROR_MEMORY = -5,
    TT_ERROR_HANDLE = -6,        /* wrong or stale handle, or the wrong kind of item */
    TT_ERROR_VALUE = -7,         /* a number or text is not acceptable */
    TT_ERROR_NOT_SUPPORTED = -8, /* part of the interface, but not built yet */
    TT_ERROR_SYSTEM = -9,        /* the operating system refused something */
    TT_ERROR_STARTED = -10       /* tt_init() was called twice */
};

TT_PUBLIC int tt_init(int api_version);
TT_PUBLIC void tt_quit(void);
TT_PUBLIC const char *tt_error_text(int error);

#ifdef __cplusplus
}
#endif

#endif
