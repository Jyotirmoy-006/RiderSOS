/*
 * infod - stand-in for the rest of the vehicle software: navigation map, music, connectivity.
 * Best effort, priority 12, round robin. It is the "noisy neighbour" the crash path must be
 * immune to.
 *
 *   map thread       draws the navigation map at a 60 fps target (about 4 ms of work per frame);
 *                    reports frames per second and late frames, like a real HMI would.
 *   service threads  one per CPU: route recalculation, media decoding, downloads. Their CPU
 *                    demand is info.load_pct of every core. Same priority as the map, so the map
 *                    stutters when they are busy - exactly what happens in an overloaded cockpit.
 *
 * Controlled through shared memory (webd sets the fields):
 *   info.load_pct   0..100   info.crash_req = 1 (segfault)   info.hang_req = 1 (map freezes)
 *
 * SPDX-License-Identifier: MIT
 */
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include "../common/rs_common.h"

static rs_shm_t *S;
static volatile uint64_t frames, late;
static volatile double sink;

static void work_us(uint64_t us)
{
    uint64_t t0 = rt_now_ns();
    double a = 0;
    int i = 0;
    while (rt_now_ns() - t0 < us * 1000ULL) {
        i++;
        a += sin(i * 0.001) * cos(i * 0.0007);
    }
    sink = a;
}

static void *map_thread(void *arg)
{
    (void)arg;
    const uint64_t period = 16666667ULL;           /* 60 fps */
    uint64_t next = rt_now_ns() + period;
    for (;;) {
        if (S->info.hang_req) {
            for (;;) work_us(1000);                /* wedged: no frames, no heartbeat */
        }
        work_us(4000);                             /* tile decode, labels, route line */
        uint64_t now = rt_now_ns();
        __sync_fetch_and_add(&frames, 1);
        if (now > next) {
            __sync_fetch_and_add(&late, 1);
            next = now + period;                   /* drop the frame, resync */
        } else {
            struct timespec ts = { (time_t)(next / 1000000000ULL), (long)(next % 1000000000ULL) };
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
            next += period;
        }
    }
    return NULL;
}

static void *service_thread(void *arg)
{
    unsigned cpu = (unsigned)(uintptr_t)arg;
    rt_pin(1u << cpu);
    for (;;) {
        int load = S->info.load_pct;
        if (load <= 0) {
            usleep(20000);
            continue;
        }
        if (load > 100) load = 100;
        uint64_t win = 10000ULL;                   /* 10 ms windows, in us */
        uint64_t busy = win * (uint64_t)(load >= 100 ? 99 : load) / 100ULL;
        work_us(busy);
        if (busy < win) usleep((useconds_t)(win - busy));
    }
    return NULL;
}

static void spawn_rr(void *(*fn)(void *), void *arg)
{
    pthread_t t;
    pthread_attr_t a;
    struct sched_param sp;
    pthread_attr_init(&a);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&a, SCHED_RR);
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = PRIO_INFOD;
    pthread_attr_setschedparam(&a, &sp);
    pthread_create(&t, &a, fn, arg);
    pthread_attr_destroy(&a);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "infod: shared state not found\n");
        return EXIT_FAILURE;
    }
    S->info.crash_req = 0;
    S->info.hang_req = 0;
    int ncpu = _syspage_ptr->num_cpu;
    if (ncpu < 1) ncpu = 1;
    if (ncpu > 16) ncpu = 16;
    S->info.threads = ncpu + 1;
    spawn_rr(map_thread, NULL);
    for (int i = 0; i < ncpu; i++) spawn_rr(service_thread, (void *)(uintptr_t)i);
    rs_event(S, 0, "infod", "infotainment up: map at 60 fps target + %d service threads, prio %d (round robin)",
             ncpu, PRIO_INFOD);
    rt_set_sched(SCHED_RR, PRIO_INFOD + 1);
    uint64_t lf = frames, ll = late, lt = rt_now_ns();
    for (;;) {
        usleep(500000);
        if (S->info.crash_req) {
            S->info.crash_req = 0;
            rs_event(S, 3, "infod", "infotainment crashing (null pointer) on request");
            volatile int *p = NULL;
            *p = 1;
        }
        if (S->info.hang_req) {
            rs_event(S, 3, "infod", "infotainment map frozen on request");
            for (;;) pause();
        }
        uint64_t now = rt_now_ns(), f = frames, l = late;
        float secs = (float)(now - lt) / 1e9f;
        S->info.fps = (float)(f - lf) / secs;
        S->info.late_pct = f > lf ? 100.0f * (float)(l - ll) / (float)(f - lf) : 100.0f;
        S->info.frames = f;
        lf = f;
        ll = l;
        lt = now;
        S->proc[PROC_INFOD].hb++;
    }
    return EXIT_SUCCESS;
}
