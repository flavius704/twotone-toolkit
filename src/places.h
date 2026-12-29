/* The lists at the left of the file chooser. Each is one piece of memory with paths, each
 * of which ends with a 0. After the last one there is an empty one. NULL if there is
 * nothing. The caller frees it. */
#ifndef TTI_PLACES_H
#define TTI_PLACES_H

/* The next path in such a list, or NULL. Start with NULL. */
const char *tti_next_path(const char *list, const char *path);
/* Is it in the list? */
int tti_has_path(const char *list, const char *path);
/* The mount that this path lies on: one of the list, or "/". */
const char *tti_mount_of(const char *mounts, const char *path);
/* Is this the same folder, or one that is in it? Only by their names. */
int tti_path_is_in(const char *path, const char *folder);

/* Home first, then the user's own folders. Whether hidden files are shown at
 * first is decided here, too: later the desktop may say both. */
char *tti_places(const char *mounts, int *shows_hidden);

/* What is mounted now and is a place for files. It only asks the system for its list, and
 * touches none of them: that could take minutes. */
char *tti_mounts(void);

/* For the tests: the same from the text of /proc/self/mounts, and of user-dirs.dirs. */
char *tti_mounts_in(const char *text);
char *tti_places_in(const char *text, const char *home);

#endif
