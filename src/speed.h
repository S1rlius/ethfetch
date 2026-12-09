// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SPEED_H
#define SPEED_H

typedef void (*speed_cb)(double frac, double mbps, void *arg);

double speed_measure(const char *url, const char *bind_ip, int secs, speed_cb cb, void *arg);

#endif
