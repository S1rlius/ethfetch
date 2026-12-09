// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NIC_H
#define NIC_H

#include <net/if.h>

struct nic {
    char name[IFNAMSIZ];
    char ip[16];
    char driver[32];
    char version[32];
    char model[256];
    unsigned vendor;
    int speed;
    int duplex;
    int max_speed;
};

int nic_scan(struct nic *out, int max, const char *only);
int nic_pick(const struct nic *list, int n);

#endif
