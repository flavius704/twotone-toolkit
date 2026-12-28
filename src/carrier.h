/* What the rest of the library knows about a display server.
 * All X code is in carrier_x.c, all Wayland code in carrier_wayland.c. */
#ifndef TTI_CARRIER_H
#define TTI_CARRIER_H

typedef struct {
    const char *name;
    int (*connect)(void); /* 0, or an error */
    void (*disconnect)(void);
} tti_carrier;

#ifdef TWOTONE_X
extern const tti_carrier tti_carrier_x;
#endif
#ifdef TWOTONE_WAYLAND
extern const tti_carrier tti_carrier_wayland;
#endif

/* Connects to a server and returns its carrier, or NULL and an error. */
const tti_carrier *tti_choose_carrier(int *error);

#endif
