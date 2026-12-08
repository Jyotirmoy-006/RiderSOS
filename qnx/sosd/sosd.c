/*
 * sosd - RiderSOS emergency call state machine and black box.
 *
 * Threads
 *   alert   (prio 55)  owns a QNX channel. crashd's verdict pulse arrives here at crashd's
 *                      priority (60); a 10 Hz timer pulse on the same channel runs the
 *                      countdown -> dispatch -> follow-up sequence.
 *   blackbox(prio 30)  writes the 10 s before and after each incident from the shared sample
 *                      ring to /data/ridersos/incidents, hashes it with SHA-256 and chains the
 *                      hash to the previous incident (tamper evident).
 *   main               resource manager for /dev/sos:
 *                        cat /dev/sos                  status
 *                        echo cancel   > /dev/sos      rider is OK (countdown or after dispatch)
 *                        echo resolve  > /dev/sos      emergency desk closes the incident
 *                        echo sos      > /dev/sos      manual SOS (panic button)
 *                        echo countdown 20 > /dev/sos  set the cancel window (5..60 s)
 *                        echo delivered <seq> <ok> <fail> <total> > /dev/sos   phone's final report
 *
 * All state lives in shared memory, so a restarted sosd continues a countdown that was
 * running, and picks up an incident that crashd parked in the mailbox while sosd was down.
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/slog2.h>
#include <sys/stat.h>
#include "../common/rs_common.h"
#include "../common/sha256.h"

#define PULSE_MAIL 1
#define PULSE_TICK 2
#define FOLLOWUP_S 60.0f

static rs_shm_t *S;
static rs_sos_t *O;
static uint64_t cps;
static pthread_mutex_t lk = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t bb_cv = PTHREAD_COND_INITIALIZER;
static uint32_t bb_want;            /* incident slot index + 1 waiting for its black box */
static slog2_buffer_t slog_buf;
static int slog_ok;
static float still_s;               /* rider motionless during countdown */
static float away_s;                /* bike ridden again during countdown / after dispatch */
static float notice_left;
static float resolved_left;


static void slog(const char *fmt, ...)
{
    if (!slog_ok) return;
    char buf[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    slog2c(slog_buf, 0, SLOG2_INFO, buf);
}


#define RIDEAWAY_KMH 10.0f
#define RIDEAWAY_S   2.0f

/* the detector is riding again (bike upright, or mount re-learned) and a fresh GNSS fix says
 * the bike moves at riding speed: someone who can ride is on it */
static int ridden_again(float *kmh)
{
    int ds = S->det.state;
    if (ds != DS_RIDING && ds != DS_CALIB) return 0;
    if (S->ghead == 0 || S->head == 0) return 0;
    rs_gps_t g = S->gring[(S->ghead - 1) % RS_GRING];
    rs_sample_t s = S->ring[(S->head - 1) % RS_RING];
    if (!g.fix || g.epoch != s.epoch || s.t - g.t > 2.0) return 0;
    *kmh = g.speed * 3.6f;
    return *kmh >= RIDEAWAY_KMH;
}

static float left_s(uint64_t now)
{
    return O->deadline_ns > now ? (float)((double)(O->deadline_ns - now) * 1e-9) : 0.0f;
}

static rs_incident_t *cur_inc(void)
{
    if (O->n_inc == 0) return NULL;
    rs_incident_t *I = &O->inc[(O->n_inc - 1) % RS_INCIDENTS];
    return I->id == O->cur_id ? I : NULL;
}

static const char *kind_word(int kind)
{
    switch (kind) {
    case DK_LOWSIDE: return "Slide-out crash";
    case DK_HIGHSIDE: return "Rider thrown";
    case DK_COLLISION: return "Collision";
    case DK_IMPACT_LOW_SPEED: return "Hit while stopped";
    case DK_TIPOVER: return "Bike fell over";
    default: return "Crash";
    }
}

static void fmt_time(double tw, char *out, size_t cap)
{
    time_t t = (time_t)tw;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(out, cap, "%H:%M:%S UTC", &tm);
}

/* compose the outbound message (SMS to contacts + emergency desk) */
static void outbox(const char *kind_line, const rs_incident_t *I, const char *tail)
{
    char when[24], loc[96];
    fmt_time(I ? I->t_wall : rs_wall(), when, sizeof(when));
    const rs_link_t *L = &S->link;
    rs_gps_t g = S->gring[(S->ghead ? S->ghead - 1 : 0) % RS_GRING];
    if (g.fix) {
        snprintf(loc, sizeof(loc), "https://maps.google.com/?q=%.5f,%.5f (+-%.0f m)", g.lat, g.lon, g.acc);
    } else if (I && (I->lat != 0.0 || I->lon != 0.0)) {
        snprintf(loc, sizeof(loc), "last known https://maps.google.com/?q=%.5f,%.5f", I->lat, I->lon);
    } else {
        snprintf(loc, sizeof(loc), "no GNSS fix");
    }
    O->out_seq++;
    snprintf(O->out_to, sizeof(O->out_to), "%s", L->contacts);
    snprintf(O->out_text, sizeof(O->out_text),
             "RiderSOS: %s - %s. %s Location: %s. Time %s.%s%s%s%s",
             L->rider[0] ? L->rider : "Rider", kind_line, tail, loc, when,
             L->blood[0] ? " Blood " : "", L->blood, L->notes[0] ? ". " : "", L->notes);
    O->out_sent_count = 0;
    O->out_failed = 0;
    O->out_total = 0;
    rs_event(S, 3, "sosd", "message #%u queued for %s", O->out_seq, L->contacts[0] ? L->contacts : "(no contacts set)");
    slog("outbox #%u: %s", O->out_seq, O->out_text);
}

/* ------------------------------------------------------------- incident intake */
static void take_mail(void)
{
    rs_mail_t m;
    for (int i = 0; i < 100; i++) {
        uint32_t s1 = S->mail.seq;
        if (s1 & 1) continue;
        __sync_synchronize();
        memcpy(&m, (const void *)&S->mail, sizeof(m));
        __sync_synchronize();
        if (S->mail.seq == s1) break;
    }
    if (m.id == 0 || m.id == O->acked) return;
    uint64_t now = ClockCycles();
    float t_sos = (float)((double)(now - m.decide_cyc) * 1e6 / (double)cps);
    float t_det = (float)((double)(m.decide_cyc - m.sample_rx_cyc) * 1e6 / (double)cps);
    pthread_mutex_lock(&lk);
    rs_seq_begin(&O->seq);
    O->acked = m.id;
    if (m.ev.verdict == DV_REJECT) {
        rs_seq_end(&O->seq);
        pthread_mutex_unlock(&lk);
        rs_event(S, 0, "sosd", "no alert: %s", m.ev.reason);
        return;
    }
    rs_hist_add(&O->sos_lat, t_sos);
    O->last_sos_us = t_sos;
    rs_incident_t *I = &O->inc[O->n_inc % RS_INCIDENTS];
    memset(I, 0, sizeof(*I));
    I->id = m.id;
    I->verdict = m.ev.verdict;
    I->kind = m.ev.kind;
    I->severity = m.ev.severity;
    I->t_wall = rs_wall();
    I->speed_kmh = m.ev.speed_before_kmh;
    I->peak_g = m.ev.peak_g;
    I->t_trig = m.ev.t_trigger;
    I->side = m.ev.side;
    I->epoch = m.epoch;
    I->lat = m.lat;
    I->lon = m.lon;
    I->t_detect_us = t_det;
    I->t_sos_us = t_sos;
    snprintf(I->reason, sizeof(I->reason), "%s", m.ev.reason);
    O->n_inc++;
    O->cur_id = m.id;
    O->severity = m.ev.severity;
    O->kind = m.ev.kind;
    if (m.ev.verdict == DV_CRASH) {
        O->state = SOS_COUNTDOWN;
        O->deadline_ns = rt_now_ns() + (uint64_t)O->countdown_s * 1000000000ULL;
        O->remaining_s = (float)O->countdown_s;
        away_s = 0;
        snprintf(O->headline, sizeof(O->headline), "%s detected - %.0f km/h, %.1f g. Help in %d s unless the rider cancels.",
                 kind_word(m.ev.kind), m.ev.speed_before_kmh, m.ev.peak_g, O->countdown_s);
        still_s = 0;
    } else {
        O->state = SOS_NOTICE;
        I->outcome = 4;
        notice_left = 20.0f;
        snprintf(O->headline, sizeof(O->headline), "Bike fell over while parked - rider notified, no emergency call.");
    }
    rs_seq_end(&O->seq);
    bb_want = (uint32_t)((O->n_inc - 1) % RS_INCIDENTS) + 1;
    pthread_cond_signal(&bb_cv);
    pthread_mutex_unlock(&lk);
    rs_event(S, m.ev.verdict == DV_CRASH ? 3 : 2, "sosd",
             "incident %u: %s, severity %d (verdict->sosd %.0f us)", m.id, kind_word(m.ev.kind), m.ev.severity, t_sos);
    slog("incident %u verdict %d kind %d sev %d: %s", m.id, m.ev.verdict, m.ev.kind, m.ev.severity, m.ev.reason);
}

static void dispatch_now(const char *why)
{
    rs_incident_t *I = cur_inc();
    O->state = SOS_DISPATCHED;
    O->followup_ns = rt_now_ns() + (uint64_t)(FOLLOWUP_S * 1e9);
    away_s = 0;
    if (I) I->outcome = 2;
    char line[160], tail[120];
    if (I) {
        snprintf(line, sizeof(line), "%s at %.0f km/h, severity %d/100", kind_word(I->kind), I->speed_kmh, I->severity);
    } else {
        snprintf(line, sizeof(line), "manual SOS");
    }
    snprintf(tail, sizeof(tail), "%s", why);
    outbox(line, I, tail);
    snprintf(O->headline, sizeof(O->headline), "HELP REQUESTED - %s. Message handed to the phone for the contacts; waiting for it to confirm.", why);
    rs_event(S, 3, "sosd", "dispatched: %s", why);
}

static void tick(void)
{
    pthread_mutex_lock(&lk);
    rs_seq_begin(&O->seq);
    switch (O->state) {
    case SOS_ARMED:
    case SOS_OBSERVING:
        O->state = S->det.state == DS_OBSERVE ? SOS_OBSERVING : SOS_ARMED;
        if (O->state == SOS_OBSERVING) {
            snprintf(O->headline, sizeof(O->headline), "Checking a hard event (%.1f g) ...", S->det.peak_g_10s);
        } else {
            snprintf(O->headline, sizeof(O->headline), "%s", S->link.connected ? "Armed - riding" : "Armed - waiting for sensors");
        }
        break;
    case SOS_COUNTDOWN: {
        /* time left comes from the deadline, not from counting ticks: a late tick or a
         * restarted sosd cannot make the rider wait longer for help */
        uint64_t now = rt_now_ns();
        O->remaining_s = left_s(now);
        if (S->det.motion_g < 0.03f) still_s += 0.1f; else still_s = 0;
        float kmh = 0;
        away_s = ridden_again(&kmh) ? away_s + 0.1f : 0.0f;
        if (away_s >= RIDEAWAY_S) {
            /* a rider who lifts the bike and rides off at 10+ km/h is able to ride: most often
             * a low-speed drop where nobody pressed I'M OK */
            rs_incident_t *I = cur_inc();
            O->state = SOS_RESOLVED;
            resolved_left = 8.0f;
            O->auto_cancels++;
            if (I) I->outcome = 1;
            snprintf(O->headline, sizeof(O->headline), "Rider rode away at %.0f km/h with %.0f s left - no call made.",
                     kmh, O->remaining_s);
            rs_event(S, 1, "sosd", "countdown ended: bike ridden again at %.0f km/h (%.1f s left)", kmh, O->remaining_s);
        } else if (now >= O->deadline_ns) {
            O->remaining_s = 0;
            char why[120];
            snprintf(why, sizeof(why), "No response for %d s%s", O->countdown_s,
                     still_s >= O->countdown_s * 0.8f ? ", rider not moving" : "");
            dispatch_now(why);
        }
        break;
    }
    case SOS_DISPATCHED: {
        uint64_t now = rt_now_ns();
        float kmh = 0;
        away_s = ridden_again(&kmh) ? away_s + 0.1f : 0.0f;
        rs_incident_t *I = cur_inc();
        if (away_s >= RIDEAWAY_S && O->moving_note != O->cur_id) {
            /* help is already called: do not cancel it, but tell the contacts */
            O->moving_note = O->cur_id;
            char tail[96];
            snprintf(tail, sizeof(tail), "The bike is being ridden at %.0f km/h. Call the rider to confirm.", kmh);
            outbox("UPDATE, bike moving again", I, tail);
        } else if (now >= O->followup_ns) {
            O->followup_ns = now + (uint64_t)(FOLLOWUP_S * 1e9);
            outbox("UPDATE, still no response", I, "Live location follows.");
        }
        break;
    }
    case SOS_NOTICE:
        notice_left -= 0.1f;
        if (notice_left <= 0) O->state = SOS_ARMED;
        break;
    case SOS_RESOLVED:
        resolved_left -= 0.1f;
        if (resolved_left <= 0) O->state = SOS_ARMED;
        break;
    default:
        O->state = SOS_ARMED;
        break;
    }
    rs_seq_end(&O->seq);
    pthread_mutex_unlock(&lk);
    S->proc[PROC_SOSD].hb++;
}

static void *alert_thread(void *arg)
{
    int chid = (int)(intptr_t)arg;
    for (;;) {
        struct _pulse p;
        int rc = MsgReceivePulse(chid, &p, sizeof(p), NULL);
        if (rc == -1) {
            if (errno != EINTR) usleep(1000);
            continue;
        }
        if (p.code == PULSE_MAIL) {
            take_mail();
        } else if (p.code == PULSE_TICK) {
            if (S->mail.id != O->acked && !(S->mail.seq & 1)) take_mail();   /* missed pulse */
            tick();
        }
    }
    return NULL;
}

/* ------------------------------------------------------------- black box */
static void *blackbox_thread(void *arg)
{
    (void)arg;
    mkdir(RS_DATA "/incidents", 0755);
    for (;;) {
        pthread_mutex_lock(&lk);
        while (bb_want == 0) pthread_cond_wait(&bb_cv, &lk);
        uint32_t slot = bb_want - 1;
        bb_want = 0;
        rs_incident_t snap = O->inc[slot];
        pthread_mutex_unlock(&lk);
        double t0 = snap.t_trig - 10.0, t1 = snap.t_trig + 10.0;
        uint32_t ep = snap.epoch;
        /* wait until 10 s after the trigger are in the ring (or 15 s pass) */
        for (int i = 0; i < 150; i++) {
            const rs_sample_t *last = &S->ring[(S->head ? S->head - 1 : 0) % RS_RING];
            if (last->t >= t1 || last->epoch != ep) break;
            usleep(100000);
        }
        char name[48], path[128], when[32];
        time_t tw = (time_t)snap.t_wall;
        struct tm tm;
        gmtime_r(&tw, &tm);
        strftime(when, sizeof(when), "%Y%m%d-%H%M%S", &tm);
        snprintf(name, sizeof(name), "INC-%s-%u", when, snap.id);
        snprintf(path, sizeof(path), RS_DATA "/incidents/%s.csv", name);
        FILE *f = fopen(path, "w");
        if (!f) {
            rs_event(S, 2, "sosd", "black box: cannot write %s: %s", path, strerror(errno));
            continue;
        }
        sha256_t h;
        sha256_init(&h);
        char line[1024];
        int n = snprintf(line, sizeof(line),
            "# RiderSOS black box %s\n# incident %u verdict %s kind %s severity %d\n# reason %s\n"
            "# trigger_t %.3f speed_kmh %.1f peak_g %.2f prev_sha256 %s\n"
            "t,ax,ay,az,gx,gy,gz\n",
            name, snap.id, det_verdict_name(snap.verdict), det_kind_name(snap.kind), snap.severity,
            snap.reason, snap.t_trig, snap.speed_kmh, snap.peak_g, O->chain[0] ? O->chain : "genesis");
        if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;
        fwrite(line, 1, (size_t)n, f);
        sha256_update(&h, line, (size_t)n);
        uint64_t hd = S->head;
        uint64_t from = hd > RS_RING - 64 ? hd - (RS_RING - 64) : 0;
        uint32_t rows = 0;
        for (uint64_t i = from; i < hd; i++) {
            rs_sample_t s = S->ring[i % RS_RING];
            if (s.epoch != ep || s.t < t0 || s.t > t1) continue;
            n = snprintf(line, sizeof(line), "%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                         s.t, s.a[0], s.a[1], s.a[2], s.w[0], s.w[1], s.w[2]);
            fwrite(line, 1, (size_t)n, f);
            sha256_update(&h, line, (size_t)n);
            rows++;
        }
        uint64_t gh = S->ghead;
        for (uint64_t i = gh > RS_GRING ? gh - RS_GRING : 0; i < gh; i++) {
            rs_gps_t g = S->gring[i % RS_GRING];
            if (g.epoch != ep || g.t < t0 || g.t > t1) continue;
            n = snprintf(line, sizeof(line), "#gps %.3f,%.6f,%.6f,%.2f,%d\n", g.t, g.lat, g.lon, g.speed, g.fix);
            fwrite(line, 1, (size_t)n, f);
            sha256_update(&h, line, (size_t)n);
        }
        fclose(f);
        uint8_t dg[32];
        char hex[65];
        sha256_final(&h, dg);
        sha256_hex(dg, hex);
        snprintf(path, sizeof(path), RS_DATA "/incidents/%s.sha256", name);
        f = fopen(path, "w");
        if (f) {
            fprintf(f, "%s  %s.csv\n", hex, name);
            fclose(f);
        }
        pthread_mutex_lock(&lk);
        rs_seq_begin(&O->seq);
        memcpy(O->chain, hex, sizeof(O->chain));
        if (O->inc[slot].id == snap.id) {
            snprintf(O->inc[slot].file, sizeof(O->inc[slot].file), "%s", name);
            memcpy(O->inc[slot].hash, hex, 16);
            O->inc[slot].hash[16] = '\0';
        }
        rs_seq_end(&O->seq);
        pthread_mutex_unlock(&lk);
        rs_event(S, 1, "sosd", "black box %s: %u samples, sha256 %.16s", name, rows, hex);
    }
    return NULL;
}

/* ------------------------------------------------------------- /dev/sos */
static const char *state_name(int s)
{
    static const char *n[] = { "ARMED", "OBSERVING", "COUNTDOWN", "DISPATCHED", "RESOLVED", "NOTICE", "OFFLINE" };
    return (s >= 0 && s <= 6) ? n[s] : "?";
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (ocb->offset > 0) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return _RESMGR_NPARTS(0);
    }
    char buf[1024];
    pthread_mutex_lock(&lk);
    rs_incident_t *I = cur_inc();
    int len = snprintf(buf, sizeof(buf),
        "RiderSOS  state %s  %s\n"
        "  countdown %d s (remaining %.1f)  incidents %u  current %u\n"
        "  sensor    %s %s  %.0f Hz\n"
        "  detector  %s  tilt %.0f deg  |a| %.2f g  speed %.0f km/h\n"
        "  timing    sample->verdict p99 %.0f us max %.0f us | verdict->sosd last %.0f us max %.0f us\n"
        "  last      %s\n"
        "  outbox    #%u -> %s (%d sent)\n",
        state_name(O->state), O->headline, O->countdown_s, O->remaining_s, O->n_inc, O->cur_id,
        S->link.connected ? "connected" : "offline", S->link.device, S->link.rate_hz,
        det_state_name(S->det.state), S->det.tilt_deg, S->det.amag_g, S->det.speed_kmh,
        rs_hist_pct(&S->det_lat, 0.99), S->det_lat.max_us, O->last_sos_us, O->sos_lat.max_us,
        I ? I->reason : "-", O->out_seq, O->out_to[0] ? O->out_to : "-", O->out_sent_count);
    pthread_mutex_unlock(&lk);
    if (len > (int)sizeof(buf)) len = sizeof(buf);
    size_t n = (size_t)len < msg->i.nbytes ? (size_t)len : msg->i.nbytes;
    ocb->offset += (off_t)n;
    MsgReply(ctp->rcvid, (long)n, buf, n);
    return _RESMGR_NOREPLY;
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    size_t nbytes = _IO_WRITE_GET_NBYTES(msg);
    char buf[96];
    size_t n = nbytes < sizeof(buf) - 1 ? nbytes : sizeof(buf) - 1;
    if (MsgRead(ctp->rcvid, buf, n, sizeof(msg->i)) == -1) return errno;
    buf[n] = '\0';
    char *nl = strchr(buf, '\n');
    if (nl) *nl = '\0';
    int v = 0, rc = EOK, fl = 0, tot = 0;
    unsigned seq = 0;
    char who[16] = "";
    pthread_mutex_lock(&lk);
    rs_seq_begin(&O->seq);
    if (strncmp(buf, "cancel", 6) == 0) {
        sscanf(buf + 6, " %15s", who);
        const char *by = who[0] ? who : "rider";
        rs_incident_t *I = cur_inc();
        if (O->state == SOS_COUNTDOWN) {
            O->remaining_s = left_s(rt_now_ns());
            O->state = SOS_RESOLVED;
            resolved_left = 8.0f;
            if (I) I->outcome = 1;
            snprintf(O->headline, sizeof(O->headline), "Cancelled by %s with %.0f s left - no call made.", by, O->remaining_s);
            rs_event(S, 1, "sosd", "countdown cancelled by %s (%.1f s left)", by, O->remaining_s);
        } else if (O->state == SOS_DISPATCHED) {
            O->state = SOS_RESOLVED;
            resolved_left = 8.0f;
            if (I) I->outcome = 3;
            outbox("rider reports OK", I, "The rider cancelled the alert after help was called.");
            snprintf(O->headline, sizeof(O->headline), "Rider reports OK - contacts informed.");
        } else {
            rc = EALREADY;
        }
    } else if (strncmp(buf, "resolve", 7) == 0) {
        rs_incident_t *I = cur_inc();
        if (O->state == SOS_DISPATCHED || O->state == SOS_COUNTDOWN) {
            O->state = SOS_RESOLVED;
            resolved_left = 8.0f;
            if (I) I->outcome = 3;
            snprintf(O->headline, sizeof(O->headline), "Incident closed by the emergency desk.");
            rs_event(S, 1, "sosd", "incident %u closed by the desk", O->cur_id);
        } else {
            rc = EALREADY;
        }
    } else if (strncmp(buf, "sos", 3) == 0) {
        rs_incident_t *I = &O->inc[O->n_inc % RS_INCIDENTS];
        memset(I, 0, sizeof(*I));
        I->id = 100000u + O->n_inc;
        I->verdict = DV_CRASH;
        I->kind = DK_NONE;
        I->severity = 100;
        I->t_wall = rs_wall();
        snprintf(I->reason, sizeof(I->reason), "manual SOS from the rider");
        O->n_inc++;
        O->cur_id = I->id;
        dispatch_now("Rider pressed SOS");
    } else if (sscanf(buf, "countdown %d", &v) == 1 && v >= 5 && v <= 60) {
        O->countdown_s = v;
        rs_event(S, 0, "sosd", "cancel window set to %d s", v);
    } else if (sscanf(buf, "delivered %u %d %d %d", &seq, &v, &fl, &tot) == 4) {
        if (seq == O->out_seq) {
            O->out_delivered = seq;          /* the phone has given its final report; it may say "failed" */
            O->out_sent_count = v;
            O->out_failed = fl;
            O->out_total = tot;
            rs_event(S, v > 0 && fl == 0 ? 1 : 3, "sosd", "message #%u: phone reports %d of %d recipient(s) accepted by the network, %d failed (delivery not confirmed)",
                     seq, v, tot, fl);
        }
    } else {
        rc = EINVAL;
    }
    rs_seq_end(&O->seq);
    pthread_mutex_unlock(&lk);
    if (rc != EOK) return rc;
    _IO_SET_WRITE_NBYTES(ctp, (long)nbytes);
    return _RESMGR_NPARTS(0);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    signal(SIGPIPE, SIG_IGN);
    cps = rt_cycles_per_sec();
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "sosd: shared state not found (start watchd)\n");
        return EXIT_FAILURE;
    }
    O = &S->sos;
    slog2_buffer_set_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.buffer_set_name = "sosd";
    cfg.num_buffers = 1;
    cfg.verbosity_level = SLOG2_INFO;
    cfg.buffer_config[0].buffer_name = "alerts";
    cfg.buffer_config[0].num_pages = 4;
    slog_ok = slog2_register(&cfg, &slog_buf, 0) == 0;

    int chid = ChannelCreate(0);
    if (chid == -1) {
        perror("sosd: ChannelCreate");
        return EXIT_FAILURE;
    }
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent sev;
    SIGEV_PULSE_INIT(&sev, coid, PRIO_SOSD, PULSE_TICK, 0);
    timer_t tid;
    struct itimerspec its = { { 0, 100000000L }, { 0, 100000000L } };
    if (coid == -1 || timer_create(CLOCK_MONOTONIC, &sev, &tid) == -1 || timer_settime(tid, 0, &its, NULL) == -1) {
        perror("sosd: timer");
        return EXIT_FAILURE;
    }
    pthread_mutex_lock(&lk);
    rs_seq_begin(&O->seq);
    if (O->countdown_s < 5 || O->countdown_s > 60) O->countdown_s = 15;
    if (O->state == SOS_COUNTDOWN && O->deadline_ns == 0) {
        O->deadline_ns = rt_now_ns() + (uint64_t)(O->remaining_s * 1e9f);
    }
    if (O->state == SOS_DISPATCHED && O->followup_ns == 0) {
        O->followup_ns = rt_now_ns() + (uint64_t)(FOLLOWUP_S * 1e9);
    }
    O->pid = getpid();
    O->chid = chid;
    rs_seq_end(&O->seq);
    pthread_mutex_unlock(&lk);

    pthread_t at, bt;
    if (rt_thread(&at, PRIO_SOSD, alert_thread, (void *)(intptr_t)chid) != 0 ||
        rt_thread(&bt, PRIO_SOSD_IO, blackbox_thread, NULL) != 0) {
        fprintf(stderr, "sosd: cannot start threads\n");
        return EXIT_FAILURE;
    }
    /* a black box that was being written when the previous sosd died: write it again */
    rs_incident_t *ci = cur_inc();
    if (ci && ci->epoch && ci->file[0] == '\0') {
        pthread_mutex_lock(&lk);
        bb_want = (uint32_t)((O->n_inc - 1) % RS_INCIDENTS) + 1;
        pthread_cond_signal(&bb_cv);
        pthread_mutex_unlock(&lk);
        rs_event(S, 2, "sosd", "start-up: finishing the black box of incident %u", ci->id);
    }
    if (S->mail.id != 0 && S->mail.id != O->acked) {
        rs_event(S, 2, "sosd", "start-up: incident %u waiting in the mailbox - handling it now", S->mail.id);
        MsgSendPulse(coid, PRIO_SOSD, PULSE_MAIL, 0);
    }

    dispatch_t *dpp = dispatch_create();
    static resmgr_connect_funcs_t cfuncs;
    static resmgr_io_funcs_t iofuncs;
    static iofunc_attr_t attr;
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfuncs, _RESMGR_IO_NFUNCS, &iofuncs);
    iofuncs.read = io_read;
    iofuncs.write = io_write;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    if (dpp == NULL || resmgr_attach(dpp, &rattr, RS_SOS_DEV, _FTYPE_ANY, 0, &cfuncs, &iofuncs, &attr) == -1) {
        perror("sosd: resmgr_attach " RS_SOS_DEV);
        return EXIT_FAILURE;
    }
    rs_event(S, 0, "sosd", "sosd up (pid %d): cancel window %d s, state %s", getpid(), O->countdown_s, state_name(O->state));
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *n = dispatch_block(ctp);
        if (n == NULL) continue;
        ctp = n;
        dispatch_handler(ctp);
    }
    return EXIT_SUCCESS;
}
