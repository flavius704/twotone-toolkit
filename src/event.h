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

#endif
