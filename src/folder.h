/* Reads folders for the file chooser without ever making the window wait. A folder of a
 * network that does not answer can block whoever touches it for minutes. So a thread
 * touches it. It shares nothing with the rest of the library: it gets a copy of the path,
 * and writes what it finds to a descriptor. If nobody reads that any more, it ends. Each
 * time, it also rings (see event.h). */
#ifndef TTI_FOLDER_H
#define TTI_FOLDER_H

#include <stdint.h>

enum {
    TTI_IS_FILE = 1,
    TTI_IS_FOLDER,
    TTI_IS_NOTHING, /* but there could be */
    TTI_IS_NOWHERE, /* nor is there the folder for it */
    TTI_IS_ELSEWHERE, /* a link to a disk in a network, which was not asked */
    TTI_IS_UNREADABLE
};
#define TTI_NO_DATE INT64_MIN

/* What can be read there: one of these, and then the bytes of the name. */
typedef struct {
    int32_t kind;
    int32_t error;   /* errno, if it cannot be read */
    int32_t length;  /* of the name, which can be any bytes but 0 and '/' */
    int32_t unused;
    int64_t size;    /* bytes, or -1 */
    int64_t changed; /* seconds since 1970, or TTI_NO_DATE */
} tti_found;

/* These return a descriptor to read from, or an error. tti_folder_stop() closes it when it
 * is at its end, or at any time before. */
void tti_folder_stop(int descriptor);

/* Everything in this folder, but not "." and "..". One with TTI_IS_UNREADABLE if it cannot
 * be read, or not to its end. */
int tti_folder_list(const char *path);
/* What is at this path? One answer without a name. */
int tti_folder_look(const char *path);
/* Makes a folder. The same kind of answer: TTI_IS_FOLDER, or TTI_IS_UNREADABLE and why. */
int tti_folder_make(const char *path);
/* What tti_places() finds. */
int tti_folder_places(const char *home, const char *file, const char *mounts);
/* What tti_system_fonts_text() finds: the first time, fontconfig may look through all files. */
int tti_folder_fonts(const char *name);
/* A byte each time when something is mounted or removed. TT_ERROR_NOT_SUPPORTED if this
 * system does not tell. */
int tti_folder_watch_mounts(void);

#endif
