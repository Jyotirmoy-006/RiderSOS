/*
 * watchd - RiderSOS supervisor (highest priority, 62).
 *
 *   watchd -b <bindir> [-w wwwdir] [-c crashd_cpumask]
 *
 * Creates the shared state, starts every RiderSOS process with its own SCHED_FIFO priority,
 * and restarts any process that dies (SIGCHLD, detected immediately) or hangs (heartbeat
 * stopped). It measures "back in service" time: from the death to the first heartbeat of the
 * replacement. The shadow detector is not hang-checked: being starved is its job.
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/neutrino.h>
#include "../common/rs_common.h"

extern char **environ;

typedef struct {
    const char *bin;
    const char *args[8];
    int prio;
    int hang_ms;             /* 0 = not hang-checked */
    pid_t pid;
    uint64_t hb_seen;
    uint64_t hb_ns;
    uint64_t died_ns;        /* waiting for first heartbeat after restart */
    uint64_t backoff_until;
    int fails;
} child_t;

static rs_shm_t *S;
static char bindir[200] = RS_DATA "/bin";
static char wwwdir[200] = RS_DATA "/www";
static char cmask[16] = "0x1";
static child_t K[PROC_N];

/* stall monitor: highest priority in the system, sleeps 1 ms at a time */
static void *stall_thread(void *arg)
{
    (void)arg;
    /* same CPU as crashd: if that virtual CPU is frozen, this thread is frozen with it */
    rt_pin((unsigned)strtoul(cmask, NULL, 0));
    uint64_t cps = rt_cycles_per_sec();
    timer_t tid;
    int chid = rt_periodic_pulse(1000000ULL, 63, 1, &tid);
    uint64_t prev = ClockCycles();
    for (;;) {
        if (chid < 0 || rt_timer_wait(chid) != 0) { usleep(1000); continue; }
        uint64_t now = ClockCycles();
        double ms = (double)(now - prev) * 1e3 / (double)cps;
        S->stall.checks++;
        if (ms > 1.5) {
            rs_stall_t *st = &S->stall;
            st->count++;
            st->last_ms = (float)(ms - 1.0);
            if (st->last_ms > st->worst_ms) st->worst_ms = st->last_ms;
            st->last_start_cyc = prev;
            st->last_end_cyc = now;
            st->last_wall = rs_wall();
            if (st->last_ms > 20.0f) {
                rs_event(S, 2, "watchd", "host stall: the virtual CPU was frozen for %.1f ms (outside QNX)", st->last_ms);
            }
        }
        prev = now;
    }
    return NULL;
}

static pid_t spawn_child(child_t *k)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/%s", bindir, k->bin);
    char *argv[10];
    int n = 0;
    argv[n++] = path;
    for (int i = 0; k->args[i] && n < 9; i++) argv[n++] = (char *)k->args[i];
    argv[n] = NULL;
    posix_spawnattr_t a;
    posix_spawnattr_init(&a);
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = k->prio;
    posix_spawnattr_setschedpolicy(&a, SCHED_FIFO);
    posix_spawnattr_setschedparam(&a, &sp);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSCHEDULER | POSIX_SPAWN_SETSCHEDPARAM);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, NULL, &a, argv, environ);
    posix_spawnattr_destroy(&a);
    if (rc != 0) {
        errno = rc;
        return -1;
    }
    return pid;
}

static void start(int i, int restart)
{
    child_t *k = &K[i];
    rs_proc_t *P = &S->proc[i];
    pid_t pid = spawn_child(k);
    if (pid < 0) {
        rs_event(S, 3, "watchd", "cannot start %s: %s", k->bin, strerror(errno));
        k->backoff_until = rt_now_ns() + 1000000000ULL;
        return;
    }
    k->pid = pid;
    k->hb_seen = P->hb;
    k->hb_ns = rt_now_ns();
    P->pid = pid;
    P->alive = 1;
    if (restart) {
        P->restarts++;
        P->last_restart_ns = rt_now_ns();
    }
}

static void reap(void)
{
    int st;
    pid_t pid;
    while ((pid = waitpid(-1, &st, WNOHANG)) > 0) {
        for (int i = 0; i < PROC_N; i++) {
            child_t *k = &K[i];
            if (k->pid != pid) continue;
            uint64_t now = rt_now_ns();
            S->proc[i].alive = 0;
            k->pid = 0;
            k->died_ns = now;
            k->fails = (now - k->hb_ns < 2000000000ULL) ? k->fails + 1 : 0;
            if (WIFSIGNALED(st)) {
                rs_event(S, 3, "watchd", "%s (pid %d) killed by signal %d - restarting", k->bin, pid, WTERMSIG(st));
            } else {
                rs_event(S, 2, "watchd", "%s (pid %d) exited with %d - restarting", k->bin, pid, WEXITSTATUS(st));
            }
            if (k->fails > 5) {
                k->backoff_until = now + 2000000000ULL;   /* crash loop: slow down */
            } else {
                start(i, 1);
            }
        }
    }
}

static void check(void)
{
    uint64_t now = rt_now_ns();
    for (int i = 0; i < PROC_N; i++) {
        child_t *k = &K[i];
        rs_proc_t *P = &S->proc[i];
        if (k->pid == 0) {
            if (now >= k->backoff_until) start(i, 1);
            continue;
        }
        if (P->hb != k->hb_seen) {
            k->hb_seen = P->hb;
            k->hb_ns = now;
            if (k->died_ns) {
                P->restart_ms = (float)(now - k->died_ns) / 1e6f;
                rs_event(S, 1, "watchd", "%s back in service %.1f ms after it died", k->bin, P->restart_ms);
                k->died_ns = 0;
            }
        } else if (k->hang_ms && now - k->hb_ns > (uint64_t)k->hang_ms * 1000000ULL) {
            rs_event(S, 3, "watchd", "%s (pid %d) stopped responding for %d ms - killing it", k->bin, k->pid, k->hang_ms);
            kill(k->pid, SIGKILL);
            k->hb_ns = now;
        }
    }
}

int main(int argc, char **argv)
{
    int opt;
    while ((opt = getopt(argc, argv, "b:w:c:")) != -1) {
        switch (opt) {
        case 'b': snprintf(bindir, sizeof(bindir), "%s", optarg); break;
        case 'w': snprintf(wwwdir, sizeof(wwwdir), "%s", optarg); break;
        case 'c': snprintf(cmask, sizeof(cmask), "%s", optarg); break;
        default:
            fprintf(stderr, "usage: watchd [-b bindir] [-w wwwdir] [-c crashd_cpumask]\n");
            return EXIT_FAILURE;
        }
    }
    S = rs_attach(1, 0);
    if (!S) {
        perror("watchd: shared memory");
        return EXIT_FAILURE;
    }
    rt_set_prio(PRIO_WATCHD);
    pthread_t stt;
    rt_thread(&stt, 63, stall_thread, NULL);
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGCHLD);
    sigprocmask(SIG_BLOCK, &set, NULL);

    K[PROC_IMUD] = (child_t){ .bin = "imud", .args = { "-p", "9000", NULL }, .prio = PRIO_IMUD, .hang_ms = 2000 };
    K[PROC_CRASHD] = (child_t){ .bin = "crashd", .args = { "-c", cmask, NULL }, .prio = PRIO_CRASHD, .hang_ms = 500 };
    K[PROC_SOSD] = (child_t){ .bin = "sosd", .args = { NULL }, .prio = PRIO_SOSD, .hang_ms = 1000 };
    K[PROC_WEBD] = (child_t){ .bin = "webd", .args = { "-p", "8080", "-w", wwwdir, "-b", bindir, NULL }, .prio = PRIO_WEBD, .hang_ms = 5000 };
    K[PROC_INFOD] = (child_t){ .bin = "infod", .args = { NULL }, .prio = PRIO_INFOD, .hang_ms = 3000 };
    K[PROC_SHADOW] = (child_t){ .bin = "crashd", .args = { "-S", NULL }, .prio = PRIO_SHADOW, .hang_ms = 0 };

    rs_event(S, 0, "watchd", "RiderSOS unit starting (watchd pid %d, prio %d)", getpid(), PRIO_WATCHD);
    /* order: alert path first, then the sensor link, then everything else */
    int order[PROC_N] = { PROC_SOSD, PROC_CRASHD, PROC_IMUD, PROC_SHADOW, PROC_INFOD, PROC_WEBD };
    for (int j = 0; j < PROC_N; j++) {
        start(order[j], 0);
        usleep(150000);
    }
    for (;;) {
        struct timespec to = { 0, 20000000L };      /* 20 ms heartbeat scan */
        siginfo_t si;
        int s = sigtimedwait(&set, &si, &to);
        if (s == SIGCHLD) reap();
        reap();
        check();
    }
    return EXIT_SUCCESS;
}
