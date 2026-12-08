/*
 * ridesim - play a ride into a running RiderSOS unit, in real time, over the same TCP link
 * the phone uses.
 *
 *   ridesim -s <scenario> [-r seed] [-x speed] [-H host] [-p port]
 *   ridesim -f <ride.rsl> [-x speed] ...        replay a ride recorded by the phone app
 *   ridesim -l                                  list scenarios
 *   -q   quick: the event happens after ~15 s instead of 30-45 s (console demo buttons)
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "../common/sim.h"

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sleep_until(uint64_t t)
{
    uint64_t n = now_ns();
    if (t > n) {
        struct timespec ts = { (time_t)((t - n) / 1000000000ULL), (long)((t - n) % 1000000000ULL) };
        nanosleep(&ts, NULL);
    }
}

static int sendall(int fd, const char *b, size_t n)
{
    while (n) {
        ssize_t w = send(fd, b, n, 0);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return -1;
        }
        b += w;
        n -= (size_t)w;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1", *file = NULL, *scn_id = "lowside";
    int port = 9000, opt;
    unsigned seed = (unsigned)time(NULL);
    double speed = 1.0;
    int quick = 0;
    while ((opt = getopt(argc, argv, "s:r:x:H:p:f:lq")) != -1) {
        switch (opt) {
        case 's': scn_id = optarg; break;
        case 'r': seed = (unsigned)strtoul(optarg, NULL, 0); break;
        case 'x': speed = atof(optarg); break;
        case 'H': host = optarg; break;
        case 'p': port = atoi(optarg); break;
        case 'f': file = optarg; break;
        case 'q': quick = 1; break;
        case 'l':
            for (int i = 0; i < SC_COUNT; i++) printf("%-10s %s\n", sim_info(i)->id, sim_info(i)->title);
            return 0;
        default:
            fprintf(stderr, "usage: ridesim -s scenario [-r seed] [-x speed] | -f ride.rsl | -l\n");
            return 1;
        }
    }
    if (speed <= 0.05) speed = 1.0;
    signal(SIGPIPE, SIG_IGN);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = inet_addr(host);
    if (fd < 0 || connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        perror("ridesim: connect");
        return 1;
    }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    char line[256];
    uint64_t t0 = now_ns();
    uint64_t base = 1000000000ULL;   /* sensor clock starts at 1 s */

    if (file) {
        FILE *f = fopen(file, "r");
        if (!f) { perror(file); return 1; }
        snprintf(line, sizeof(line), "H sim replay %s\n", strrchr(file, '/') ? strrchr(file, '/') + 1 : file);
        sendall(fd, line, strlen(line));
        long long first = -1;
        while (fgets(line, sizeof(line), f)) {
            long long ns;
            if ((line[0] == 'S' || line[0] == 'G') && sscanf(line + 1, " %lld", &ns) == 1) {
                if (first < 0) first = ns;
                sleep_until(t0 + (uint64_t)((double)(ns - first) / speed));
            } else if (line[0] != 'P') {
                continue;
            }
            if (sendall(fd, line, strlen(line)) != 0) break;
        }
        fclose(f);
    } else {
        int scn = sim_find(scn_id);
        if (scn < 0) { fprintf(stderr, "unknown scenario %s (ridesim -l)\n", scn_id); return 1; }
        static sim_t s;
        sim_init(&s, scn, seed);
        if (quick && s.t_event > 15.0 && s.t_event < 1e8) {
            /* demo: the event after ~15 s of riding (fewer turns to learn the mount axes from) */
            double shift = s.t_event - 15.0;
            s.t_event -= shift;
            s.t_end -= shift;
        }
        snprintf(line, sizeof(line), "H sim %s #%u\n", scn_id, seed);
        sendall(fd, line, strlen(line));
        sim_out_t o;
        while (sim_next(&s, &o)) {
            sleep_until(t0 + (uint64_t)(o.t * 1e9 / speed));
            uint64_t ns = base + (uint64_t)(o.t * 1e9);
            int n;
            if (o.kind == 1) {
                n = snprintf(line, sizeof(line), "G %llu %.6f %.6f %.2f %.1f %d\n", (unsigned long long)ns,
                             o.lat, o.lon, o.speed, o.fix ? 4.0 : 999.0, o.fix);
            } else {
                n = snprintf(line, sizeof(line), "S %llu %.4f %.4f %.4f %.4f %.4f %.4f\n", (unsigned long long)ns,
                             o.a[0], o.a[1], o.a[2], o.w[0], o.w[1], o.w[2]);
            }
            if (sendall(fd, line, (size_t)n) != 0) break;
        }
    }
    sleep(1);
    close(fd);
    return 0;
}
