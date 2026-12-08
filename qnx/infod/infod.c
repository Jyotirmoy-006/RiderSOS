/*
 * infod - stand-in for the rest of the vehicle software: navigation map rendering, music,
 * connectivity. Best effort, priority 12, round robin. It is the "noisy neighbour" the crash
 * path must be immune to.
 *
 * Controlled through shared memory (webd sets the fields):
 *   info.load_pct   0..100  CPU demand on every core (100 = all cores busy 97% of the time)
 *   info.crash_req  1       segfault on purpose (watchd restarts it)
 *   info.hang_req   1       stop answering (watchd notices the missing heartbeat and kills it)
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
static volatile uint64_t frames;
static volatile double sink;

/* one "map frame": a fixed amount of floating-point work (~1 ms on a laptop core) */
static void render_frame(void)
{
    double a = 0;
    for (int i = 1; i < 120000; i++) a += sin(i * 0.001) * cos(i * 0.0007);
    sink = a;
    __sync_fetch_and_add(&frames, 1);
}

static void *worker(void *arg)
{
    unsigned cpu = (unsigned)(uintptr_t)arg;
    rt_pin(1u << cpu);
    for (;;) {
        int load = S->info.load_pct;
        if (S->info.hang_req) {
            for (;;) render_frame();      /* wedged: no heartbeat any more */
        }
        if (load <= 0) {
            /* idle infotainment still draws ~20 frames/s */
            render_frame();
            usleep(50000);
            continue;
        }
        if (load > 100) load = 100;
        uint64_t win = 10000000ULL;      /* 10 ms windows */
        uint64_t busy = win * (uint64_t)(load >= 100 ? 97 : load) / 100ULL;
        uint64_t t0 = rt_now_ns();
        while (rt_now_ns() - t0 < busy) render_frame();
        uint64_t used = rt_now_ns() - t0;
        if (used < win) usleep((useconds_t)((win - used) / 1000ULL));
    }
    return NULL;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "infod: shared state not found\n");
        return EXIT_FAILURE;
    }
    if (S->info.crash_req || S->info.hang_req) {
        S->info.crash_req = 0;
        S->info.hang_req = 0;
    }
    int ncpu = _syspage_ptr->num_cpu;
    if (ncpu < 1) ncpu = 1;
    if (ncpu > 16) ncpu = 16;
    S->info.threads = ncpu;
    for (int i = 0; i < ncpu; i++) {
        pthread_t t;
        pthread_attr_t a;
        struct sched_param sp;
        pthread_attr_init(&a);
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&a, SCHED_RR);
        memset(&sp, 0, sizeof(sp));
        sp.sched_priority = PRIO_INFOD;
        pthread_attr_setschedparam(&a, &sp);
        pthread_create(&t, &a, worker, (void *)(uintptr_t)i);
        pthread_attr_destroy(&a);
    }
    rs_event(S, 0, "infod", "infotainment up: %d render threads at prio %d (round robin)", ncpu, PRIO_INFOD);
    rt_set_sched(SCHED_RR, PRIO_INFOD + 1);
    uint64_t last = frames, lt = rt_now_ns();
    for (;;) {
        usleep(250000);
        if (S->info.crash_req) {
            S->info.crash_req = 0;
            rs_event(S, 3, "infod", "infotainment crashing (null pointer) on request");
            volatile int *p = NULL;
            *p = 1;
        }
        if (S->info.hang_req) {
            rs_event(S, 3, "infod", "infotainment frozen on request");
            for (;;) pause();
        }
        uint64_t now = rt_now_ns(), f = frames;
        S->info.fps = (float)(f - last) * 1e9f / (float)(now - lt);
        S->info.frames = f;
        last = f;
        lt = now;
        S->proc[PROC_INFOD].hb++;
    }
    return EXIT_SUCCESS;
}
