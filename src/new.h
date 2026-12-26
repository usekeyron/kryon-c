#ifndef KRYON_NEW_H
#define KRYON_NEW_H

/* Creates the folder `name` with a starter project. Returns the process exit
 * code: 0 in success, 1 on a file system error, 2 on a bad name. */
int new_project(const char *name);

#endif
