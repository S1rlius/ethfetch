// SPDX-License-Identifier: GPL-3.0-or-later
#include "ids.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const dirs[] = {
    "/usr/share/hwdata/",
    "/usr/share/misc/",
    "/usr/share/",
    "/var/lib/usbutils/",
    NULL,
};

static void copy(char *dst, size_t len, const char *src)
{
    size_t n = strcspn(src, "\r\n");
    if (n >= len)
        n = len - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static FILE *open_db(const char *file)
{
    char path[256];
    for (int i = 0; dirs[i]; i++) {
        snprintf(path, sizeof path, "%s%s", dirs[i], file);
        FILE *f = fopen(path, "r");
        if (f)
            return f;
    }
    return NULL;
}

int ids_lookup(const char *file, unsigned vendor, unsigned device,
               char *vname, size_t vlen, char *dname, size_t dlen)
{
    FILE *f = open_db(file);
    if (!f)
        return -1;

    char line[512], *end;
    int in = 0, found = -1;

    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        if (line[0] != '\t') {
            if (in)
                break;
            if (strtoul(line, &end, 16) == vendor && end - line == 4 && end[0] == ' ') {
                in = 1;
                found = 0;
                copy(vname, vlen, end + 2);
            }
            continue;
        }
        if (!in || line[1] == '\t')
            continue;
        if (strtoul(line + 1, &end, 16) == device && end - (line + 1) == 4) {
            copy(dname, dlen, end + 2);
            break;
        }
    }

    fclose(f);
    return found;
}
