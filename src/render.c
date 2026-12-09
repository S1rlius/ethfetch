// SPDX-License-Identifier: GPL-3.0-or-later
#include "render.h"
#include "logos.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BAR 10
#define GAP 3
#define LBL 14
#define ROW 512
#define MAXROWS 10

static int g_color, g_cols = 100, g_rows = 50, g_col, g_show = 1, g_size = -1;
static const struct logo *g_force;
static const char *RST = "", *BLD = "", *DIM = "", *YEL = "", *GRN = "", *ACC = "";

void ui_init(int color)
{
    struct winsize ws;

    g_color = color;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0)
            g_cols = ws.ws_col;
        if (ws.ws_row > 0)
            g_rows = ws.ws_row;
    }
    if (color) {
        RST = "\033[0m";
        BLD = "\033[1m";
        DIM = "\033[2m";
        YEL = "\033[33m";
        GRN = "\033[32m";
    }
}

static const struct logo *logo_find(const char *name)
{
    for (int i = 0; i < NLOGOS; i++)
        if (!strcasecmp(logos[i].name, name))
            return &logos[i];
    return NULL;
}

int ui_logo_exists(const char *name)
{
    return logo_find(name) != NULL;
}

int ui_config(int show_logo, const char *name, int size)
{
    g_show = show_logo;
    g_size = size;
    g_force = name ? logo_find(name) : NULL;
    return !name || g_force;
}

void ui_print_names(FILE *f)
{
    for (int i = 0; i < NLOGOS; i++)
        fprintf(f, "%s%s", i ? ", " : "", logos[i].name);
    fputc('\n', f);
}

static int vw(const char *s)
{
    int w = 0;
    for (; *s; s++)
        if ((unsigned char)*s >= 8 && ((unsigned char)*s & 0xC0) != 0x80)
            w++;
    return w;
}

static int var_width(const struct variant *v)
{
    int w = 0;
    for (int i = 0; i < v->n; i++) {
        int x = vw(v->lines[i]);
        if (x > w)
            w = x;
    }
    return w;
}

static const struct logo *logo_for(unsigned vendor)
{
    for (int i = 0; i < NLOGOS; i++)
        for (int j = 0; j < 4; j++)
            if (logos[i].ids[j] && logos[i].ids[j] == vendor)
                return &logos[i];
    return &logos[NLOGOS - 1];
}

static const struct variant *pick(const struct logo *lg)
{
    if (g_size >= 0)
        return &lg->v[g_size];
    for (int i = 0; i < 3; i++) {
        const struct variant *v = &lg->v[i];
        if (v->n <= g_rows - 4 && var_width(v) + GAP + LBL + BAR + 16 <= g_cols)
            return v;
    }
    return &lg->v[2];
}

static void put_logo(const struct logo *lg, const char *line, int pad)
{
    const char *c1 = g_color ? lg->c1 : "", *c2 = g_color ? lg->c2 : "";

    fputs(c1, stdout);
    for (; *line; line++) {
        if (*line == '\001')
            fputs(c2, stdout);
        else if (*line == '\002')
            fputs(c1, stdout);
        else
            putchar(*line);
    }
    fputs(RST, stdout);
    printf("%*s", pad, "");
}

void ui_list_logos(void)
{
    for (int i = 0; i < NLOGOS; i++) {
        const struct logo *lg = &logos[i];
        char ids[64] = "";

        for (int j = 0; j < 4 && lg->ids[j]; j++)
            snprintf(ids + strlen(ids), sizeof ids - strlen(ids), "%s%04x", j ? " " : "", lg->ids[j]);
        printf("%s%s%-10s%s %-16s", BLD, g_color ? lg->accent : "", lg->name, RST, ids[0] ? ids : "(fallback)");
        for (int k = 0; k < 3; k++)
            printf("  %c %2dx%-2d", "lms"[k], lg->v[k].n, var_width(&lg->v[k]));
        putchar('\n');
    }
}

void ui_preview(int size)
{
    for (int i = 0; i < NLOGOS; i++) {
        const struct logo *lg = &logos[i];
        for (int k = 0; k < 3; k++) {
            if (size >= 0 && k != size)
                continue;
            printf("%s%s%s [%c]\n", BLD, g_color ? lg->accent : "", lg->name, "lms"[k]);
            for (int j = 0; j < lg->v[k].n; j++) {
                put_logo(lg, lg->v[k].lines[j], 0);
                putchar('\n');
            }
            putchar('\n');
        }
        fputs(RST, stdout);
    }
}

static void fmt_speed(char *b, size_t n, double mbps)
{
    if (mbps >= 1000)
        snprintf(b, n, "%.3g Gb/s", mbps / 1000);
    else
        snprintf(b, n, "%.0f Mb/s", mbps);
}

static void kv(char *d, const char *key, const char *col, const char *val)
{
    snprintf(d, ROW, "%s%s%-*s%s %s%s%s", BLD, ACC, LBL, key, RST, col, val, RST);
}

static void net_row(char *d, double frac, double mbps)
{
    char v[160], s[32] = "";

    if (mbps > 0)
        fmt_speed(s, sizeof s, mbps);

    if (frac < 0) {
        snprintf(v, sizeof v, "%s—%s", DIM, RST);
    } else if (frac >= 1) {
        if (mbps > 0)
            snprintf(v, sizeof v, "%s%s%s", GRN, s, RST);
        else
            snprintf(v, sizeof v, "%sunavailable%s", YEL, RST);
    } else {
        char bar[BAR * 3 + 1] = "";
        int f = (int)(frac * BAR);
        for (int i = 0; i < BAR; i++)
            strcat(bar, i < f ? "█" : "░");
        snprintf(v, sizeof v, "%s%s%s %3d%% %s%s%s", ACC, bar, RST, (int)(frac * 100), DIM, s, RST);
    }
    snprintf(d, ROW, "%s%s%-*s%s %s", BLD, ACC, LBL, "Max (internet)", RST, v);
}

static void clip(char *s, int avail)
{
    if ((int)strlen(s) > avail) {
        s[avail - 3] = 0;
        strcat(s, "...");
    }
}

int ui_card(const struct nic *n, double frac, double mbps, int *net_idx)
{
    const struct logo *lg = g_force ? g_force : logo_for(n->vendor);
    const struct variant *vr = pick(lg);
    char rows[MAXROWS][ROW], host[64] = "localhost", rule[256] = "", s[64], v[256];
    int nr = 0, lw = g_show ? var_width(vr) : 0, gap = g_show ? GAP : 0, avail;

    ACC = g_color ? lg->accent : "";
    g_col = lw + gap + 1;
    avail = g_cols - lw - gap - LBL - 1;
    if (avail < 12)
        avail = 12;

    gethostname(host, sizeof host - 1);
    snprintf(rows[nr++], ROW, "%s%s%s%s@%s%s%s%s", BLD, ACC, n->name, RST, BLD, ACC, host, RST);

    for (int i = 0, len = (int)(strlen(n->name) + 1 + strlen(host)); i < len && i < 60; i++)
        strcat(rule, "─");
    snprintf(rows[nr++], ROW, "%s%s%s", DIM, rule, RST);

    snprintf(v, sizeof v, "%s", n->model[0] ? n->model : "unknown");
    clip(v, avail);
    kv(rows[nr++], "Model", "", v);

    if (n->driver[0])
        snprintf(v, sizeof v, n->version[0] ? "%s %s" : "%s", n->driver, n->version);
    else
        snprintf(v, sizeof v, "unknown");
    clip(v, avail);
    kv(rows[nr++], "Driver", "", v);

    kv(rows[nr++], "IP", n->ip[0] ? "" : DIM, n->ip[0] ? n->ip : "no address");

    if (n->speed > 0) {
        fmt_speed(s, sizeof s, n->speed);
        snprintf(v, sizeof v, "%s%s", s, n->duplex == 1 ? " Full" : n->duplex == 0 ? " Half" : "");
        kv(rows[nr++], "Link", n->max_speed > n->speed ? YEL : "", v);
    } else {
        kv(rows[nr++], "Link", YEL, "no link");
    }

    if (n->max_speed > 0) {
        fmt_speed(s, sizeof s, n->max_speed);
        kv(rows[nr++], "Max (system)", "", s);
    } else {
        kv(rows[nr++], "Max (system)", DIM, "unknown");
    }

    *net_idx = -1;
    if (frac > NET_OMIT) {
        net_row(rows[nr], frac, mbps);
        *net_idx = nr++;
    }

    int ln = g_show ? vr->n : 0;
    int total = ln > nr ? ln : nr;
    int ls = (total - ln) / 2, rs = (total - nr) / 2;
    for (int i = 0; i < total; i++) {
        int li = i - ls, r = i - rs;
        if (g_show) {
            if (li >= 0 && li < ln)
                put_logo(lg, vr->lines[li], lw - vw(vr->lines[li]));
            else
                printf("%*s", lw, "");
            printf("%*s", gap, "");
        }
        if (r >= 0 && r < nr)
            fputs(rows[r], stdout);
        putchar('\n');
    }
    if (*net_idx >= 0)
        *net_idx += rs;
    fflush(stdout);
    return total;
}

void ui_net_update(int below, double frac, double mbps)
{
    char row[ROW];

    net_row(row, frac, mbps);
    printf("\033[%dA\033[%dG%s\033[K\033[%dB\r", below, g_col, row, below);
    fflush(stdout);
}