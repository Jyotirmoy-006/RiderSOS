/*
 * rs_shm.h - RiderSOS shared state ("/ridersos" shared memory object).
 *
 * Single-writer rule: every block below has exactly one writer process, named in its
 * comment. Readers use the seqlock (odd = being written) or monotonic counters, so a reader
 * can never block a writer, and a crashed writer can never leave a lock held.
 *
 * The sample ring and the incident mailbox live here on purpose: if crashd or sosd is killed,
 * watchd restarts it and it continues from the same memory without losing samples or alerts.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef RIDERSOS_SHM_H
#define RIDERSOS_SHM_H
#include <stdint.h>
#include "detect.h"

#define RS_SHM       "/ridersos"
#define RS_MAGIC     0x52534f53u        /* "RSOS" */
#define RS_VERSION   6
#define RS_SOS_DEV   "/dev/sos"
#define RS_DATA      "/data/ridersos"

#define RS_RING      16384              /* IMU samples (~40 s at 400 Hz) */
#define RS_GRING     128                /* GNSS fixes */
#define RS_EVENTS    64                 /* event log lines */
#define RS_INCIDENTS 16
#define RS_LATBINS   2980               /* 1 us bins to 2 ms, then 100 us bins to 100 ms */

/* priorities (SCHED_FIFO). Higher runs first. */
#define PRIO_WATCHD   62
#define PRIO_CRASHD   60
#define PRIO_SOSD     55
#define PRIO_IMUD     50
#define PRIO_SOSD_IO  30                /* black-box writer, file I/O */
#define PRIO_WEBD     20
#define PRIO_INFOD    12                /* infotainment / navigation: best effort */
#define PRIO_SHADOW   12                /* the same detector without real-time priority */

enum { PROC_IMUD = 0, PROC_CRASHD, PROC_SOSD, PROC_WEBD, PROC_INFOD, PROC_SHADOW, PROC_N };

static inline void rs_seq_begin(volatile uint32_t *s) { (*s)++; __sync_synchronize(); }
static inline void rs_seq_end(volatile uint32_t *s)   { __sync_synchronize(); (*s)++; }

typedef struct {
    double t;                /* s, sensor clock of the current source epoch */
    uint64_t rx_cyc;         /* ClockCycles() when imud received it */
    float a[3], w[3];
    uint32_t epoch;          /* changes when the sensor source changes */
    uint32_t pad;
} rs_sample_t;

typedef struct {
    double t;
    double lat, lon;
    float speed;             /* m/s */
    float acc;               /* m, horizontal accuracy */
    int32_t fix;
    uint32_t epoch;
} rs_gps_t;

typedef struct {
    uint32_t count[RS_LATBINS + 1];
    uint64_t n;
    float max_us;
    float last_us;
} rs_hist_t;

/* written by imud */
typedef struct {
    volatile uint32_t seq;
    int connected;           /* sensor source connected */
    int source;              /* 0 none, 1 phone, 2 simulator, 3 replay */
    uint32_t epoch;
    char device[40];         /* phone model / "ridesim lowside" */
    float rate_hz;           /* measured sample rate */
    float link_gap_ms;       /* longest gap between packets in the last second */
    uint64_t rx_samples, rx_bytes, rx_gps, bad_lines;
    uint64_t last_rx_ns;
    int phones;              /* phones connected for alerts (downlink) */
    /* rider profile pushed by the phone */
    char rider[40], blood[8], notes[80], contacts[120];
} rs_link_t;

/* written by crashd (and by the shadow crashd into shadow) */
typedef struct {
    volatile uint32_t seq;
    int pid;
    int chid;                /* crashd's channel: imud pulses it when samples arrive */
    int running;
    int state;               /* enum det_state */
    float amag_g, tilt_deg, gyro, speed_kmh, motion_g;
    float peak_g_10s;
    float lean_deg, pitch_deg; /* attitude estimate, + = leaning left / nose up */
    int lean_src;            /* 0 turn physics, 1 gravity + learned axes, 2 tilt only */
    int axes_ok;             /* lateral axis of the bike learned from turns */
    uint64_t processed;      /* samples processed */
    uint64_t ticks, misses;  /* 1 kHz ticks, ticks over budget */
    uint64_t lost;           /* samples overwritten before processing */
    uint64_t host_misses;    /* misses that overlapped a hypervisor stall (QNX was not running) */
    uint64_t host_delayed;   /* samples whose wait spans a hypervisor stall (kept out of the histogram) */
    float tick_max_us;       /* worst tick execution time */
    float jitter_max_us;     /* worst timer wake-up lateness */
    uint32_t n_triggers, n_crash, n_tipover, n_reject;
    uint32_t n_realign;      /* mount re-learned (sensor moved / dropped) */
    det_event_t last;        /* last decided incident */
    uint64_t last_seq;
} rs_det_t;

/* crashd -> sosd: incident mailbox (writer: crashd; ack: sosd) */
typedef struct {
    volatile uint32_t seq;   /* seqlock */
    uint32_t id;             /* incident number, increments */
    det_event_t ev;
    uint64_t decide_cyc;     /* ClockCycles() at verdict */
    uint64_t sample_rx_cyc;  /* rx time of the sample that produced the verdict */
    uint32_t epoch;          /* sensor source epoch of the incident */
    double lat, lon;
    float gps_acc;
    int gps_fix;
} rs_mail_t;

/* crashd checkpoint (writer: crashd). The whole detector state after every tick, in two slots
 * written alternately, so a restarted crashd continues the same incident from where the old
 * one stopped instead of starting blind. */
typedef struct {
    volatile uint32_t seq;   /* seqlock: odd while being written */
    uint32_t valid;
    uint64_t gen;            /* increments with every write; the newer valid slot wins */
    uint32_t epoch;          /* sensor source the state belongs to */
    uint32_t pad;
    uint64_t rd, gd;         /* next sample / GNSS fix to process */
    det_t det;
} rs_ckpt_t;

enum sos_state { SOS_ARMED = 0, SOS_OBSERVING, SOS_COUNTDOWN, SOS_DISPATCHED, SOS_RESOLVED,
                 SOS_NOTICE, SOS_OFFLINE };

typedef struct {
    uint32_t id;
    int verdict, kind, severity, outcome;
    int side;                /* +1 lying on its left, -1 right, 0 unknown */    /* outcome: 0 open 1 cancelled 2 dispatched 3 resolved 4 notice */
    double t_wall;           /* unix time */
    double t_trig;           /* sensor time of the trigger */
    uint32_t epoch;
    float speed_kmh, peak_g;
    double lat, lon;
    float t_detect_us;       /* sample rx -> verdict */
    float t_sos_us;          /* verdict -> sosd state change */
    char reason[96];
    char file[48];           /* black box file name */
    char hash[17];           /* first 16 hex of SHA-256 of the black box */
} rs_incident_t;

/* written by sosd */
typedef struct {
    volatile uint32_t seq;
    int pid;
    int chid;                /* pulse channel crashd connects to */
    int state;               /* enum sos_state */
    uint32_t cur_id;
    int countdown_s;         /* configured */
    float remaining_s;       /* in COUNTDOWN */
    int severity, kind;
    char headline[120];
    uint32_t acked;          /* last mailbox id handled */
    uint32_t n_inc;
    rs_incident_t inc[RS_INCIDENTS];   /* ring, n_inc % RS_INCIDENTS */
    /* outbox for the phone (SMS) and the bridge (cloud desk / SMS gateway) */
    uint32_t out_seq;
    char out_to[120];
    char out_text[400];
    uint32_t out_delivered;  /* phone reported "sent" for this out_seq */
    int out_sent_count;
    int out_failed, out_total; /* phone's final report: recipients that failed / recipients in total */
    float last_sos_us;       /* verdict -> sosd */
    char chain[65];          /* SHA-256 of the last black box (hash chain head) */
    rs_hist_t sos_lat;
    /* deadlines on CLOCK_MONOTONIC (ns): late ticks or a sosd restart cannot stretch them */
    uint64_t deadline_ns;    /* COUNTDOWN: help is called at this time */
    uint64_t followup_ns;    /* DISPATCHED: next "still no response" update */
    uint32_t moving_note;    /* incident id for which "bike moving again" was sent */
    uint32_t auto_cancels;   /* countdowns ended because the rider rode away */
} rs_sos_t;

typedef struct {
    int pid;
    uint32_t restarts;
    uint64_t hb;             /* heartbeat counter, written by the process itself */
    uint64_t last_restart_ns;
    float restart_ms;        /* death detected -> new process running */
    int alive;
} rs_proc_t;

/* written by infod / webd (demo controls) */
typedef struct {
    int load_pct;            /* requested CPU load of the infotainment stack, all cores */
    int threads;
    float fps;               /* map frames per second it manages to draw (target 60) */
    float late_pct;          /* frames that missed their 16.7 ms slot */
    uint64_t frames;
    int crash_req, hang_req;
} rs_info_t;

/* written by watchd's stall monitor (prio 63, 1 ms sleeps). If the highest-priority thread in
 * the system oversleeps, nothing inside QNX delayed it: the virtual CPU was not running
 * (QEMU / WSL / Windows host). On real hardware this stays at 0. */
typedef struct {
    uint64_t count;
    float worst_ms, last_ms;
    uint64_t last_start_cyc, last_end_cyc;
    double last_wall;
    uint64_t checks;
} rs_stall_t;

typedef struct {
    uint64_t seq;
    double t_wall;
    int level;               /* 0 info 1 good 2 warn 3 bad */
    char src[8];
    char text[112];
} rs_event_t;

typedef struct {
    uint32_t magic, size, version;
    uint64_t boot_ns;
    /* sample ring: writer imud */
    volatile uint64_t head;
    rs_sample_t ring[RS_RING];
    volatile uint64_t ghead;
    rs_gps_t gring[RS_GRING];
    rs_link_t link;
    rs_det_t det;            /* crashd (real-time) */
    rs_det_t shadow;         /* crashd -S (no real-time priority) */
    rs_hist_t det_lat;       /* crashd: sample rx -> processed, us */
    rs_hist_t shadow_lat;
    rs_mail_t mail;
    rs_ckpt_t ckpt[2];       /* crashd */
    uint32_t ckpt_restores;  /* crashd: restores without 5 s of healthy running in between */
    uint32_t ckpt_used;      /* crashd: times a restart continued from a checkpoint */
    rs_sos_t sos;
    rs_proc_t proc[PROC_N];  /* writer watchd (hb: each process) */
    rs_info_t info;
    rs_stall_t stall;
    volatile uint64_t ev_head;
    rs_event_t ev[RS_EVENTS];
} rs_shm_t;

#endif
