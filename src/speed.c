// SPDX-License-Identifier: GPL-3.0-or-later
#include "speed.h"

#include <curl/curl.h>
#include <stdint.h>
#include <time.h>

#define CONNS 8
#define BUFSZ 524288L
#define WARMUP 0.25
#define TICK 0.1

struct sink {
    uint64_t bytes;
    double first;
    int warmed;
    double tw;
    uint64_t bw;
};

static const char *const defaults[] = {
    "https://speed.cloudflare.com/__down?bytes=100000000",
    "https://proof.ovh.net/files/1Gb.dat",
    NULL,
};

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static size_t on_data(char *p, size_t size, size_t nmemb, void *user)
{
    struct sink *k = user;
    (void)p;
    if (!k->bytes)
        k->first = now();
    k->bytes += size * nmemb;
    return size * nmemb;
}

static double rate(const struct sink *k)
{
    double t = now();

    if (!k->bytes)
        return -1;
    if (k->warmed && t - k->tw > 0.3)
        return (double)(k->bytes - k->bw) * 8 / 1e6 / (t - k->tw);
    double dt = t - k->first;
    return (double)k->bytes * 8 / 1e6 / (dt < 0.05 ? 0.05 : dt);
}

static CURL *make(const char *url, const char *ip, struct sink *k)
{
    CURL *h = curl_easy_init();
    if (!h)
        return NULL;
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, k);
    curl_easy_setopt(h, CURLOPT_INTERFACE, ip);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "ethfetch");
    curl_easy_setopt(h, CURLOPT_BUFFERSIZE, BUFSZ);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(h, CURLOPT_FRESH_CONNECT, 1L);
    curl_easy_setopt(h, CURLOPT_FORBID_REUSE, 1L);
    curl_easy_setopt(h, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    return h;
}

static double run(const char *url, const char *ip, int secs, speed_cb cb, void *arg)
{
    struct sink k = {0, 0, 0, 0, 0};
    CURL *h[CONNS];
    CURLM *m = curl_multi_init();
    int live = 0, running = 0;

    for (int i = 0; i < CONNS; i++) {
        h[i] = make(url, ip, &k);
        if (h[i]) {
            curl_multi_add_handle(m, h[i]);
            live++;
        }
    }

    double t0 = now(), last = 0;
    while (live > 0) {
        curl_multi_perform(m, &running);

        CURLMsg *msg;
        int left;
        while ((msg = curl_multi_info_read(m, &left))) {
            if (msg->msg != CURLMSG_DONE)
                continue;
            curl_multi_remove_handle(m, msg->easy_handle);
            if (msg->data.result == CURLE_OK && now() - t0 < secs)
                curl_multi_add_handle(m, msg->easy_handle);
            else
                live--;
        }

        double t = now() - t0;
        if (!k.warmed && k.bytes && t >= secs * WARMUP) {
            k.warmed = 1;
            k.tw = now();
            k.bw = k.bytes;
        }
        if (t >= secs)
            break;
        if (cb && t - last >= TICK) {
            last = t;
            cb(t / secs, k.bytes ? rate(&k) : 0, arg);
        }
        curl_multi_poll(m, NULL, 0, 50, NULL);
    }

    double r = rate(&k);
    for (int i = 0; i < CONNS; i++) {
        if (!h[i])
            continue;
        curl_multi_remove_handle(m, h[i]);
        curl_easy_cleanup(h[i]);
    }
    curl_multi_cleanup(m);

    if (cb && r > 0)
        cb(1.0, r, arg);
    return r;
}

double speed_measure(const char *url, const char *bind_ip, int secs, speed_cb cb, void *arg)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if (url)
        return run(url, bind_ip, secs, cb, arg);

    for (int i = 0; defaults[i]; i++) {
        double r = run(defaults[i], bind_ip, secs, cb, arg);
        if (r > 0)
            return r;
    }
    return -1;
}