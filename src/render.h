// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RENDER_H
#define RENDER_H

#include <stdio.h>

#include "nic.h"

#define NET_OMIT (-2.0)
#define NET_NONE (-1.0)

void ui_init(int color);
int ui_config(int show_logo, const char *name, int size);
int ui_logo_exists(const char *name);
void ui_print_names(FILE *f);
void ui_list_logos(void);
void ui_preview(int size);
int ui_card(const struct nic *n, double frac, double mbps, int *net_idx);
void ui_net_update(int below, double frac, double mbps);

#endif