/*
 * hog - burn CPU at a given priority on every core (stress test).
 *   hog [-p prio] [-t seconds]
 * SPDX-License-Identifier: MIT
 */
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>

static volatile double sink;

static void *spin(void *arg)
{
    unsigned cpu = (unsigned)(uintptr_t)arg;
    ThreadCtl(_NTO_TCTL_RUNMASK, (void *)(uintptr_t)(1u << cpu));
    double a = 1.0;
    for (;;) {
        for (int i = 0; i < 1000000; i++) a = a * 1.0000001 + 1e-9;
        sink = a;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    int prio = 12, secs = 0, opt;
    while ((opt = getopt(argc, argv, "p:t:")) != -1) {
        if (opt == 'p') prio = atoi(optarg);
        if (opt == 't') secs = atoi(optarg);
    }
    int n = _syspage_ptr->num_cpu;
    for (int i = 0; i < n; i++) {
        pthread_attr_t a;
        struct sched_param sp;
        pthread_t t;
        pthread_attr_init(&a);
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&a, SCHED_RR);
        memset(&sp, 0, sizeof(sp));
        sp.sched_priority = prio;
        pthread_attr_setschedparam(&a, &sp);
        pthread_create(&t, &a, spin, (void *)(uintptr_t)i);
    }
    printf("hog: %d threads at prio %d%s\n", n, prio, secs ? "" : " (until killed)");
    if (secs) {
        sleep((unsigned)secs);
        return 0;
    }
    for (;;) pause();
}
