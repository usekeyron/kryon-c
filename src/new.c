#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* for mkdir with -std=c11 */
#endif

#include "new.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define make_dir(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_dir(path) mkdir((path), 0777)
#endif

#define MAX_NAME 64

/* Only letters, digits, '-' and '_', so a name can never leave the current
 * folder. A leading '-' s rejected because it looks like an option. */
static bool valid_name(const char *name) {
    size_t n = strlen(name);
    if (n == 0 || n > MAX_NAME || name[0] == '-') {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!isalnum(c) && c != '-' && c != '_') {
            return false;
        }
    }
    return true;
}

/* Writes `dir/file`. The text is a format with at most one %s: the name. */
static bool write_file(const char *dir, const char *file, const char *format) {
    char path[MAX_NAME + 32];
    snprintf(path, sizeof path, "%s/%s", dir, file);

    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "kryon: cannot create '%s'\n", path);
        return false;
    }
    bool ok = fprintf(f, format, dir) >= 0;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        fprintf(stderr, "kryon: cannot write '%s'\n", path);
    }
    return ok;
}

int new_project(const char *name) {
    if (!valid_name(name)) {
        fprintf(stderr,
                "kryon: invalid name '%s' (use letters, digits, '-' and '_')\n",
                name);
        return 2;
    }

    /* mkdir fails if the path exists, so nothing is ever overwritten. */
    if (make_dir(name) != 0) {
        if (errno == EEXIST) {
            fprintf(stderr, "kryon '%s' already exists\n", name);
        } else {
            fprintf(stderr, "kryon: cannot create folder '%s'\n", name);
        }
        return 1;
    }

    if (!write_file(name, "main.kry",
                    "// %s: a new Kryon project\n"
                    "let name = \"Kryon\";\n"
                    "\"Hello from \" + name + \"!\";\n") ||
        !write_file(name, "README.md",
                    "# %s\n\nA Kryon project.\n\n"
                    "```\nkryon run main.kry\n```\n") ||
        !write_file(name, ".gitignore", "build/\n")) {
        return 1;
    }

    printf("Created '%s'. Run it with: kryon run %s/main.kry\n", name, name);
    return 0;
}
