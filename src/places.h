/* The lists at the left of the file chooser. Each is one piece of memory with paths, each
 * of which ends with a 0. After the last one there is an empty one. NULL if there is
 * nothing. The caller frees it. */
#ifndef TTI_PLACES_H
#define TTI_PLACES_H

/* Copies the text, and returns where it ends, so that another can follow. */
char *tti_append(char *to, const char *text);
/* The next path in such a list, or NULL. Start with NULL. */
const char *tti_next_path(const char *list, const char *path);
/* Is it in the list? */
int tti_has_path(const char *list, const char *path);
/* The mount that this path lies on: one of the list, or "/". */
const char *tti_mount_of(const char *mounts, const char *path);
/* Is this the same folder, or one that is in it? Only by their names. */
int tti_path_is_in(const char *path, const char *folder);

/* The folder of the user, without a '/' at its end, as a list with only that. */
char *tti_home(void);
/* A file with settings of the user. The name begins with a '/'. */
char *tti_config_file(const char *home, const char *name);
/* The whole file, or NULL if it is none, or cannot be read, and then errno says why. */
char *tti_read_file(const char *path);
/* Home first, then the folders in that file that exist. mounts is the text that
 * tti_mounts_text() returned. It reads files, so it has to run in a thread: Home itself can
 * be on a network that does not answer. */
char *tti_places(const char *home, const char *file, const char *mounts);

/* What is mounted now, in the form of /proc/mounts, or NULL. It only asks the system
 * for its list, and touches none of them: that could take minutes. */
char *tti_mounts_text(void);
/* Those that are a place for files. */
char *tti_mounts_in(const char *text);
/* Those that may not answer: disks in a network, and the like. */
char *tti_distant_in(const char *text);
/* May this path be asked for, links and all? Not if the way leads over one of the distant
 * mounts, except when from, a folder that is in use anyway, lies on the same one. */
int tti_is_near(const char *path, const char *from, const char *distant);

/* For the test: what the text of the file says, whether it exists or not. */
char *tti_places_in(const char *text, const char *home);

#endif
