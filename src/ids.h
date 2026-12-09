// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef IDS_H
#define IDS_H

#include <stddef.h>

int ids_lookup(const char *file, unsigned vendor, unsigned device,
               char *vname, size_t vlen, char *dname, size_t dlen);

#endif
