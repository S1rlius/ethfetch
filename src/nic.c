// SPDX-License-Identifier: GPL-3.0-or-later
#define _GNU_SOURCE
#include "nic.h"
#include "ids.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <linux/ethtool.h>
#include <linux/sockios.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/utsname.h>
#include <unistd.h>

#define MASK_WORDS 127

static const unsigned mode_speed[] = {
    10, 10, 100, 100, 1000, 1000, 0, 0, 0, 0, 0, 0, 10000, 0, 0, 2500, 0,
    1000, 10000, 10000, 10000, 20000, 20000, 40000, 40000, 40000, 40000,
    56000, 56000, 56000, 56000, 25000, 25000, 25000, 50000, 50000,
    100000, 100000, 100000, 100000, 50000, 1000, 10000, 10000, 10000,
    10000, 10000, 2500, 5000,
};

static int rd(char *buf, size_t n, const char *fmt, ...)
{
    char path[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(path, sizeof path, fmt, ap);
    va_end(ap);

    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    char *r = fgets(buf, (int)n, f);
    fclose(f);
    if (!r)
        return -1;
    buf[strcspn(buf, "\n")] = 0;
    return 0;
}

static int rdhex(unsigned *v, const char *ifn, const char *leaf)
{
    char b[32];
    if (rd(b, sizeof b, "/sys/class/net/%s/%s", ifn, leaf))
        return -1;
    *v = (unsigned)strtoul(b, NULL, 16);
    return 0;
}

static int exists(const char *ifn, const char *leaf)
{
    char p[256];
    snprintf(p, sizeof p, "/sys/class/net/%s/%s", ifn, leaf);
    return access(p, F_OK) == 0;
}

static int is_phys(const char *n)
{
    return exists(n, "device") && !exists(n, "wireless") && !exists(n, "phy80211");
}

static void shorten(char *s)
{
    static const char *const cut[] = {
        " Corporation", " Corp", " Inc", " Co.", " Co,", " Co ", " Ltd",
        " Semiconductor", " Electronics", ",", NULL,
    };
    char *lb = strchr(s, '['), *rb = lb ? strchr(lb, ']') : NULL;
    if (lb && rb && rb > lb + 1) {
        memmove(s, lb + 1, (size_t)(rb - lb - 1));
        s[rb - lb - 1] = 0;
        return;
    }
    char *at = s + strlen(s);
    for (int i = 0; cut[i]; i++) {
        char *p = strstr(s, cut[i]);
        if (p && p > s && p < at)
            at = p;
    }
    *at = 0;
}

static void model(struct nic *n)
{
    unsigned v = 0, d = 0;
    const char *db = "pci.ids";

    if (rdhex(&v, n->name, "device/vendor") || rdhex(&d, n->name, "device/device")) {
        db = "usb.ids";
        if (rdhex(&v, n->name, "device/../idVendor") || rdhex(&d, n->name, "device/../idProduct"))
            return;
    }
    n->vendor = v;

    char vn[128] = "", dn[128] = "";
    ids_lookup(db, v, d, vn, sizeof vn, dn, sizeof dn);
    shorten(vn);

    if (vn[0] && dn[0])
        snprintf(n->model, sizeof n->model, "%s %s", vn, dn);
    else if (dn[0])
        snprintf(n->model, sizeof n->model, "%s", dn);
    else
        snprintf(n->model, sizeof n->model, "%s%s%04x:%04x", vn, vn[0] ? " " : "", v, d);
}

static void driver(int fd, struct nic *n)
{
    struct ethtool_drvinfo di;
    struct ifreq ifr;
    struct utsname un;

    memset(&di, 0, sizeof di);
    memset(&ifr, 0, sizeof ifr);
    di.cmd = ETHTOOL_GDRVINFO;
    snprintf(ifr.ifr_name, IFNAMSIZ, "%s", n->name);
    ifr.ifr_data = (void *)&di;
    if (ioctl(fd, SIOCETHTOOL, &ifr) < 0)
        return;

    snprintf(n->driver, sizeof n->driver, "%s", di.driver);
    snprintf(n->version, sizeof n->version, "%s", di.version);
    if (!uname(&un) && !strcmp(n->version, un.release))
        n->version[0] = 0;
}

static void query_link(int fd, struct nic *n)
{
    union {
        struct ethtool_link_settings s;
        unsigned char raw[sizeof(struct ethtool_link_settings) + 3 * MASK_WORDS * 4];
    } l;
    struct ifreq ifr;

    memset(&ifr, 0, sizeof ifr);
    memset(&l, 0, sizeof l);
    snprintf(ifr.ifr_name, IFNAMSIZ, "%s", n->name);
    ifr.ifr_data = (void *)&l;
    l.s.cmd = ETHTOOL_GLINKSETTINGS;

    if (ioctl(fd, SIOCETHTOOL, &ifr) == 0 && l.s.link_mode_masks_nwords < 0) {
        l.s.cmd = ETHTOOL_GLINKSETTINGS;
        l.s.link_mode_masks_nwords = -l.s.link_mode_masks_nwords;
        if (ioctl(fd, SIOCETHTOOL, &ifr) == 0) {
            int words = l.s.link_mode_masks_nwords;
            const uint32_t *sup = (const uint32_t *)(const void *)(l.raw + sizeof l.s);
            if (words > MASK_WORDS)
                words = MASK_WORDS;

            for (int b = 0; b < words * 32; b++) {
                if (b >= (int)(sizeof mode_speed / sizeof *mode_speed))
                    break;
                if ((sup[b / 32] >> (b % 32)) & 1 && (int)mode_speed[b] > n->max_speed)
                    n->max_speed = mode_speed[b];
            }
            if (l.s.speed && l.s.speed != (uint32_t)-1)
                n->speed = (int)l.s.speed;
            n->duplex = l.s.duplex == DUPLEX_FULL ? 1 : l.s.duplex == DUPLEX_HALF ? 0 : -1;
            return;
        }
    }

    char b[32];
    if (!rd(b, sizeof b, "/sys/class/net/%s/speed", n->name) && atoi(b) > 0)
        n->speed = atoi(b);
}

static void address(struct nic *n, const struct ifaddrs *ifa)
{
    for (; ifa; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET || strcmp(ifa->ifa_name, n->name))
            continue;
        const struct sockaddr_in *sin = (const struct sockaddr_in *)(const void *)ifa->ifa_addr;
        inet_ntop(AF_INET, &sin->sin_addr, n->ip, sizeof n->ip);
        return;
    }
}

int nic_scan(struct nic *out, int max, const char *only)
{
    struct ifaddrs *ifa = NULL;
    struct if_nameindex *ni = if_nameindex();
    int fd = socket(AF_INET, SOCK_DGRAM, 0), n = 0;

    if (!ni || fd < 0) {
        if (ni)
            if_freenameindex(ni);
        if (fd >= 0)
            close(fd);
        return 0;
    }
    if (getifaddrs(&ifa))
        ifa = NULL;

    for (struct if_nameindex *p = ni; p->if_index && n < max; p++) {
        if (only ? strcmp(only, p->if_name) : !is_phys(p->if_name))
            continue;
        struct nic *c = &out[n++];
        memset(c, 0, sizeof *c);
        snprintf(c->name, sizeof c->name, "%s", p->if_name);
        c->speed = c->duplex = c->max_speed = -1;
        address(c, ifa);
        driver(fd, c);
        query_link(fd, c);
        model(c);
    }

    if (ifa)
        freeifaddrs(ifa);
    if_freenameindex(ni);
    close(fd);
    return n;
}

int nic_pick(const struct nic *list, int n)
{
    FILE *f = fopen("/proc/net/route", "r");
    char line[256], ifn[32], dst[16];

    if (f) {
        if (fgets(line, sizeof line, f)) {
            while (fgets(line, sizeof line, f)) {
                if (sscanf(line, "%31s %15s", ifn, dst) != 2 || strcmp(dst, "00000000"))
                    continue;
                for (int i = 0; i < n; i++) {
                    if (!strcmp(list[i].name, ifn)) {
                        fclose(f);
                        return i;
                    }
                }
            }
        }
        fclose(f);
    }
    for (int i = 0; i < n; i++)
        if (list[i].ip[0])
            return i;
    return 0;
}
