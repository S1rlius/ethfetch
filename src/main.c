// SPDX-License-Identifier: GPL-3.0-or-later
#include "nic.h"
#include "render.h"
#include "speed.h"

#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define VERSION "1.0.0"
#define MAXNIC 16

enum { OPT_LIST = 1001, OPT_PREVIEW, OPT_JSON };

static char restore[32];
static int restore_len;

static void on_signal(int sig)
{
    ssize_t r = write(STDOUT_FILENO, restore, (size_t)restore_len);
    (void)r;
    (void)sig;
    _exit(130);
}

static void on_progress(double frac, double mbps, void *arg)
{
    ui_net_update(*(int *)arg, frac, mbps);
}

static void usage(void)
{
    puts("ethfetch " VERSION " - network card fetch\n"
         "\n"
         "usage: ethfetch [options]\n"
         "\n"
         "  -i, --interface IF    show a specific interface\n"
         "  -a, --all             show all physical interfaces\n"
         "  -n, --no-speedtest    skip the internet speed test\n"
         "  -t, --time SECS       speed test duration, 1-60 (default 5)\n"
         "  -u, --url URL         custom download URL for the speed test\n"
         "\n"
         "  -l, --logo NAME       use another logo (also --logo-NAME)\n"
         "  -L, --no-logo         print info without a logo\n"
         "  -s, --size SIZE       logo size: auto, l, m, s (default auto)\n"
         "      --list-logos      list logos, their vendor IDs and sizes\n"
         "      --preview         draw all logos (honors --size)\n"
         "\n"
         "      --json            machine-readable output\n"
         "      --no-color        disable colors\n"
         "  -V, --version         print version\n"
         "  -h, --help            this help");
}

static char **expand_args(int argc, char **argv)
{
    char **out = malloc(sizeof *out * ((size_t)argc + 1));
    if (!out)
        return argv;
    for (int i = 0; i < argc; i++) {
        out[i] = argv[i];
        if (!strncmp(argv[i], "--logo-", 7) && ui_logo_exists(argv[i] + 7)) {
            size_t n = strlen(argv[i]) + 8;
            char *s = malloc(n);
            if (s) {
                snprintf(s, n, "--logo=%s", argv[i] + 7);
                out[i] = s;
            }
        }
    }
    out[argc] = NULL;
    return out;
}

static int parse_size(const char *s)
{
    if (!strcasecmp(s, "auto"))
        return -1;
    if (!strcasecmp(s, "l") || !strcasecmp(s, "large"))
        return 0;
    if (!strcasecmp(s, "m") || !strcasecmp(s, "medium"))
        return 1;
    if (!strcasecmp(s, "s") || !strcasecmp(s, "small"))
        return 2;
    return -2;
}

static void json_str(const char *s)
{
    putchar('"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\')
            printf("\\%c", c);
        else if (c < 0x20)
            printf("\\u%04x", c);
        else
            putchar(c);
    }
    putchar('"');
}

static void json_opt(const char *s)
{
    if (s[0])
        json_str(s);
    else
        fputs("null", stdout);
}

static void json_int(int v)
{
    if (v > 0)
        printf("%d", v);
    else
        fputs("null", stdout);
}

static void print_json(const struct nic *l, int n, int def, double mbps)
{
    puts("[");
    for (int i = 0; i < n; i++) {
        fputs("  {\"interface\": ", stdout);
        json_str(l[i].name);
        fputs(", \"ip\": ", stdout);
        json_opt(l[i].ip);
        fputs(", \"model\": ", stdout);
        json_opt(l[i].model);
        fputs(", \"driver\": ", stdout);
        json_opt(l[i].driver);
        fputs(", \"driver_version\": ", stdout);
        json_opt(l[i].version);
        fputs(", \"link_mbps\": ", stdout);
        json_int(l[i].speed);
        fputs(", \"duplex\": ", stdout);
        fputs(l[i].duplex == 1 ? "\"full\"" : l[i].duplex == 0 ? "\"half\"" : "null", stdout);
        fputs(", \"max_mbps\": ", stdout);
        json_int(l[i].max_speed);
        fputs(", \"internet_mbps\": ", stdout);
        if (i == def && mbps > 0)
            printf("%.0f", mbps);
        else
            fputs("null", stdout);
        printf("}%s\n", i + 1 < n ? "," : "");
    }
    puts("]");
}

int main(int argc, char **argv)
{
    static const struct option opts[] = {
        {"interface", required_argument, NULL, 'i'},
        {"all", no_argument, NULL, 'a'},
        {"no-speedtest", no_argument, NULL, 'n'},
        {"time", required_argument, NULL, 't'},
        {"url", required_argument, NULL, 'u'},
        {"logo", required_argument, NULL, 'l'},
        {"no-logo", no_argument, NULL, 'L'},
        {"size", required_argument, NULL, 's'},
        {"list-logos", no_argument, NULL, OPT_LIST},
        {"preview", no_argument, NULL, OPT_PREVIEW},
        {"json", no_argument, NULL, OPT_JSON},
        {"no-color", no_argument, NULL, 'C'},
        {"version", no_argument, NULL, 'V'},
        {"help", no_argument, NULL, 'h'},
        {0, 0, 0, 0},
    };
    const char *iface = NULL, *url = NULL, *logo = NULL;
    int all = 0, test = 1, secs = 5, color = -1, show = 1, size = -1, action = 0, json = 0, c;
    char **args = expand_args(argc, argv);

    while ((c = getopt_long(argc, args, "i:ant:u:l:Ls:Vh", opts, NULL)) != -1) {
        switch (c) {
        case 'i': iface = optarg; break;
        case 'a': all = 1; break;
        case 'n': test = 0; break;
        case 't': secs = atoi(optarg); break;
        case 'u': url = optarg; break;
        case 'l': logo = optarg; break;
        case 'L': show = 0; break;
        case 's': size = parse_size(optarg); break;
        case OPT_LIST: action = 1; break;
        case OPT_PREVIEW: action = 2; break;
        case OPT_JSON: json = 1; break;
        case 'C': color = 0; break;
        case 'V': puts("ethfetch " VERSION); return 0;
        case 'h': usage(); return 0;
        default: usage(); return 2;
        }
    }
    if (size == -2) {
        fputs("ethfetch: size must be auto, l, m or s\n", stderr);
        return 2;
    }
    if (secs < 1)
        secs = 1;
    if (secs > 60)
        secs = 60;

    int tty = isatty(STDOUT_FILENO);
    const char *term = getenv("TERM");
    if (color < 0)
        color = tty && !json && !getenv("NO_COLOR") && !(term && !strcmp(term, "dumb"));
    ui_init(color);

    if (!ui_config(show, logo, size)) {
        fprintf(stderr, "ethfetch: unknown logo '%s'\navailable: ", logo);
        ui_print_names(stderr);
        return 2;
    }
    if (action == 1) {
        ui_list_logos();
        return 0;
    }
    if (action == 2) {
        ui_preview(size);
        return 0;
    }

    struct nic list[MAXNIC];
    int cnt = nic_scan(list, MAXNIC, iface);
    if (cnt <= 0) {
        fprintf(stderr, "ethfetch: %s\n", iface ? "interface not found" : "no physical network interface found");
        return 1;
    }

    int def = nic_pick(list, cnt);
    int first = all ? 0 : def, last = all ? cnt : def + 1;
    const struct nic *t = &list[def];
    double mbps = -1;

    if (test && (!tty || json) && t->ip[0])
        mbps = speed_measure(url, t->ip, secs, NULL, NULL);

    if (json) {
        print_json(list + first, last - first, def - first, mbps);
        return 0;
    }

    int below = 0;
    for (int i = first; i < last; i++) {
        int sep = i > first, idx;
        double frac = !test ? NET_OMIT : i != def ? NET_NONE : tty ? 0 : 1;
        if (sep)
            putchar('\n');
        int lines = ui_card(&list[i], frac, mbps, &idx);
        if (test && tty) {
            if (i == def)
                below = lines - idx;
            else if (i > def)
                below += lines + sep;
        }
    }

    if (test && tty) {
        if (t->ip[0]) {
            restore_len = snprintf(restore, sizeof restore, "\033[%dB\r\033[?25h", below);
            signal(SIGINT, on_signal);
            signal(SIGTERM, on_signal);
            fputs("\033[?25l", stdout);
            mbps = speed_measure(url, t->ip, secs, on_progress, &below);
            fputs("\033[?25h", stdout);
        }
        ui_net_update(below, 1.0, mbps);
    }
    return 0;
}