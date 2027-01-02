/* Waiting for events, and the queue of those the program has not seen. */
#ifndef TTI_EVENT_H
#define TTI_EVENT_H

#include "carrier.h"
#include "twotone.h"

/* The server in use. NULL before tt_init() and after tt_quit(). */
extern const tti_carrier *tti_server;

int tti_events_start(void); /* 0, or an error */
void tti_events_stop(void);

/* Copies the event to the end of the queue. If there is no memory for it, the
 * next tt_wait() says so. */
void tti_event_add(const tt_event *event);
/* The server's clock for what is being handled now, in milliseconds. Events that
 * are added have this age, until the next call. 0: not known. */
void tti_event_time(uint32_t server_time);
/* Do two clocks agree? Works out how old something is; for the test, too. */
int tti_event_age(uint32_t now, uint32_t server_time);
/* Forgets the events of a window that is closed. */
void tti_events_forget(int window_handle);
/* This one, of this item, is not true any more. Type 0: all of them. */
void tti_event_forget(int type, int item_handle);

/* Another program wants what ours offers, and reads it from the other end of this. It is ours
 * from now on, also after an error. 0, or an error. */
int tti_event_wanted(int fd);

/* Our clock. */
int64_t tti_clock_ms(void);

/* Descriptors of our own. An event comes for them as after tt_watch(), but the program is
 * never told to wait for them. So whoever writes to the other end has to ring, too. */
int tti_watch(int fd); /* 0, or an error */
void tti_unwatch(int fd);
/* This one only ends the sleep: the carrier looks by itself what has come. A program with its own
 * loop is told of it. */
int tti_watch_silently(int fd);
/* For a thread of ours: something to ring with, which it closes itself, or -1. */
int tti_bell(void);
void tti_ring(int bell);
/* Starts a thread of ours, which ends by itself. 0, or an error. */
int tti_thread(void *(*work)(void *), void *given);
/* Waits for this descriptor alone. Only for a time that nobody notices. */
int tti_can_read_soon(int fd, int timeout_ms);
/* No waiting, and not for programs that ours starts. 1, or 0 if the system refuses. */
int tti_make_ours(int fd);

#endif
