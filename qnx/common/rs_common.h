/*
 * rs_common.h - helpers shared by the RiderSOS processes (header-only).
 * SPDX-License-Identifier: MIT
 */
#ifndef RIDERSOS_COMMON_H
#define RIDERSOS_COMMON_H
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "rs_shm.h"
#include "rtutil.h"

static inline double rs_wall(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* Map the shared state. create = 1 only for watchd. Waits up to wait_ms for it to exist. */
static inline rs_shm_t *rs_attach(int create, int wait_ms)
{
    int fd = -1;
    for (int waited = 0; fd < 0; waited += 50) {
        fd = shm_open(RS_SHM, create ? (O_RDWR | O_CREAT) : O_RDWR, 0660);
        if (fd >= 0 || waited >= wait_ms) {
            break;
        }
        usleep(50000);
    }
    if (fd < 0) {
        return NULL;
    }
    if (create) {
        struct stat sb;
        if (fstat(fd, &sb) != 0 || (size_t)sb.st_size < sizeof(rs_shm_t)) {
            if (ftruncate(fd, sizeof(rs_shm_t)) != 0) {
                close(fd);
                return NULL;
            }
        }
    }
    rs_shm_t *S = mmap(NULL, sizeof(rs_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (S == MAP_FAILED) {
        return NULL;
    }
    if (create && (S->magic != RS_MAGIC || S->size != sizeof(rs_shm_t) || S->version != RS_VERSION)) {
        memset(S, 0, sizeof(*S));
        S->size = sizeof(rs_shm_t);
        S->version = RS_VERSION;
        S->boot_ns = rt_now_ns();
        __sync_synchronize();
        S->magic = RS_MAGIC;
    }
    for (int waited = 0; S->magic != RS_MAGIC && waited < wait_ms; waited += 20) {
        usleep(20000);
    }
    if (S->magic != RS_MAGIC || S->size != sizeof(rs_shm_t)) {
        munmap(S, sizeof(rs_shm_t));
        return NULL;
    }
    return S;
}

/* Multi-writer event log: slot claimed with an atomic increment. */
static inline void rs_event(rs_shm_t *S, int level, const char *src, const char *fmt, ...)
{
    if (!S) {
        return;
    }
    uint64_t n = __sync_fetch_and_add(&S->ev_head, 1);
    rs_event_t *e = &S->ev[n % RS_EVENTS];
    e->seq = 0;
    __sync_synchronize();
    e->t_wall = rs_wall();
    e->level = level;
    snprintf(e->src, sizeof(e->src), "%s", src);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->text, sizeof(e->text), fmt, ap);
    va_end(ap);
    __sync_synchronize();
    e->seq = n + 1;
}

static inline void rs_hist_add(rs_hist_t *h, float us)
{
    int b = us < 0 ? 0 : us < 2000.0f ? (int)us : 2000 + (int)((us - 2000.0f) / 100.0f);
    if (b > RS_LATBINS) {
        b = RS_LATBINS;
    }
    h->count[b]++;
    h->n++;
    h->last_us = us;
    if (us > h->max_us) {
        h->max_us = us;
    }
}

static inline float rs_hist_pct(const rs_hist_t *h, double p)
{
    if (h->n == 0) {
        return 0.0f;
    }
    uint64_t want = (uint64_t)(p * (double)h->n);
    if (want < 1) {
        want = 1;
    }
    uint64_t acc = 0;
    for (int i = 0; i <= RS_LATBINS; i++) {
        acc += h->count[i];
        if (acc >= want) {
            /* upper edge of the bin */
            return i < 2000 ? (float)i + 1.0f : 2000.0f + (float)(i - 1999) * 100.0f;
        }
    }
    return h->max_us;
}

#endif
