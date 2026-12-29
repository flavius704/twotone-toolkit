/* The icon of the program: ink and paper, like everything else. */
#ifndef TTI_ICON_H
#define TTI_ICON_H

/* It is shown in its own size, and also enlarged in whole steps, never smoothed. */
enum { TTI_ICON_MOST = 128, TTI_ICON_STEPS = 3 };

typedef struct {
    int width, height;
    int stride;                /* bytes from one row to the next */
    const unsigned char *bits; /* the highest bit is the left one, 1 is ink */
} tti_icon;

/* What tt_set_icon() was told, or the snail. */
const tti_icon *tti_icon_now(void);
/* The snail again. */
void tti_icon_forget(void);

#endif
