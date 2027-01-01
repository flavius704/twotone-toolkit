/* Inside of the trash, for the test. */
#ifndef TTI_TRASH_H
#define TTI_TRASH_H

/* The folder of the user's trash on a disk that does not have the home folder, made if it is
 * missing. top is the top folder of the disk. The caller frees it. NULL: errno says why. */
char *tti_trash_at(const char *top);

#endif
