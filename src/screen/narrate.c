/* The words on Unspilt's own screen. See narrate.h. */
#include "narrate.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const GRIPS[] = { "rest", "open", "power", "tripod", "pinch", "lateral", "point" };
#define N_GRIPS (int)(sizeof GRIPS / sizeof GRIPS[0])

/* ---- the status line ---- */

static const char *find_key(const char *line, const char *key)
{
    char pat[40];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(line, pat);
    return p ? p + strlen(pat) : NULL;
}

static int get_str(const char *line, const char *key, char *out, size_t len)
{
    const char *p = find_key(line, key);
    if (!p || *p != '"') {
        return -1;
    }
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < len) {
        out[i++] = *p++;
    }
    out[i] = 0;
    return *p == '"' ? 0 : -1;
}

static int get_u64(const char *line, const char *key, uint64_t *v)
{
    const char *p = find_key(line, key);
    if (!p) {
        return -1;
    }
    char *end;
    unsigned long long x = strtoull(p, &end, 10);
    if (end == p) {
        return -1;
    }
    *v = x;
    return 0;
}

static int get_f(const char *line, const char *key, double *v)
{
    const char *p = find_key(line, key);
    if (!p) {
        return -1;
    }
    char *end;
    double x = strtod(p, &end);
    if (end == p) {
        return -1;
    }
    *v = x;
    return 0;
}

static int get_bool(const char *line, const char *key, int *v)
{
    const char *p = find_key(line, key);
    if (!p) {
        return -1;
    }
    if (!strncmp(p, "true", 4)) {
        *v = 1;
        return 0;
    }
    if (!strncmp(p, "false", 5)) {
        *v = 0;
        return 0;
    }
    return -1;
}

int hand_status_parse(const char *line, hand_status_t *s)
{
    memset(s, 0, sizeof *s);
    if (!line || get_str(line, "grip", s->grip, sizeof s->grip)) {
        return -1;
    }
    uint64_t v = 0;
    int bad = 0;
    bad |= get_str(line, "last_cls", s->last_cls, sizeof s->last_cls);
    bad |= get_f(line, "last_conf", &s->last_conf);
    bad |= get_u64(line, "last_end_sample", &v);
    s->last_end_sample = (uint32_t)v;
    bad |= get_u64(line, "decisions", &s->decisions);
    bad |= get_u64(line, "late", &s->late);
    bad |= get_u64(line, "silences", &s->silences);
    bad |= get_u64(line, "decoder_kills", &s->decoder_kills);
    bad |= get_u64(line, "decoder_starts", &s->decoder_starts);
    bad |= get_u64(line, "ms_since_decision", &s->ms_since_decision);
    bad |= get_bool(line, "holding_alone", &s->holding_alone);
    /* fields older builds may not have */
    if (get_u64(line, "cues", &s->cues)) s->cues = 0;
    if (get_bool(line, "calibrating", &s->calibrating)) s->calibrating = 0;
    if (get_str(line, "prompt", s->prompt, sizeof s->prompt)) s->prompt[0] = '\0';
    if (get_bool(line, "recalibrate_suggested", &s->recalibrate_suggested)) s->recalibrate_suggested = 0;
    const char *p = find_key(line, "decoder_pid");
    s->decoder_pid = p ? atoi(p) : 0;
    if (bad) {
        return -1;
    }
    s->valid = 1;
    return 0;
}

const char *screen_grip(const hand_status_t *s)
{
    return strcmp(s->grip, "rest") ? s->grip : "open";
}

void format_count(uint64_t v, char *out, size_t len)
{
    char raw[32];
    snprintf(raw, sizeof raw, "%llu", (unsigned long long)v);
    size_t n = strlen(raw), o = 0;
    for (size_t i = 0; i < n && o + 2 < len; i++) {
        if (i && (n - i) % 3 == 0) {
            out[o++] = ',';
        }
        out[o++] = raw[i];
    }
    out[o] = 0;
}

/* ---- the narrator ---- */

void narrator_init(narrator_t *n)
{
    memset(n, 0, sizeof *n);
}

static void add_event(narrator_t *n, int kind, uint64_t t)
{
    if (n->n_events == 16) {
        memmove(n->event_ms, n->event_ms + 1, 15 * sizeof n->event_ms[0]);
        memmove(n->event_kind, n->event_kind + 1, 15 * sizeof n->event_kind[0]);
        n->n_events = 15;
    }
    n->event_ms[n->n_events] = t;
    n->event_kind[n->n_events++] = kind;
}

static int cause_of(const narrator_t *n, const hand_status_t *s)
{
    int killed = s->decoder_kills > n->kills_at_quiet;
    int restarted = s->decoder_starts > n->starts_at_quiet;
    return killed && restarted ? CAUSE_KILLED_RESTARTED : killed ? CAUSE_KILLED
         : restarted ? CAUSE_RESTARTED : CAUSE_NONE;
}

void narrator_update(narrator_t *n, const hand_status_t *s, uint64_t now)
{
    const char *g = screen_grip(s);
    if (!n->have) {
        n->have = 1;
        n->prev = *s;
        snprintf(n->grip_now, sizeof n->grip_now, "%s", g);
        n->grip_since_ms = now;
        n->kills_seen = s->decoder_kills;
        n->starts_seen = s->decoder_starts;
        return;
    }
    if (strcmp(g, n->grip_now)) {
        snprintf(n->grip_now, sizeof n->grip_now, "%s", g);
        n->grip_since_ms = now;
    }
    /* a silence begins: remember what the hand held and the counters before it */
    if (s->holding_alone && !n->quiet_since_ms) {
        uint64_t back = s->ms_since_decision < 10000 ? s->ms_since_decision : 10000;
        n->quiet_since_ms = now > back ? now - back : 1;
        n->kills_at_quiet = n->prev.decoder_kills < s->decoder_kills ? n->prev.decoder_kills : s->decoder_kills;
        n->starts_at_quiet = n->prev.decoder_starts < s->decoder_starts ? n->prev.decoder_starts : s->decoder_starts;
        snprintf(n->grip_before_quiet, sizeof n->grip_before_quiet, "%s", screen_grip(&n->prev));
    } else if (!s->holding_alone && n->quiet_since_ms) {
        n->back_at_ms = now;
        n->back_cause = cause_of(n, s);
        n->back_same_grip = !strcmp(n->grip_before_quiet, g);
        n->quiet_since_ms = 0;
    } else if (!n->quiet_since_ms && s->decoder_starts > n->prev.decoder_starts && n->prev.decoder_starts > 0) {
        /* a crash SLM repaired between two looks: no silence seen, but a new decoder */
        n->back_at_ms = now;
        n->back_cause = CAUSE_RESTARTED;
        n->back_same_grip = !strcmp(screen_grip(&n->prev), g);
    }
    if (s->decoder_kills > n->kills_seen) {
        add_event(n, 1, now);
    }
    if (s->decoder_starts > n->starts_seen && n->starts_seen > 0) {
        add_event(n, 2, now);
    }
    n->kills_seen = s->decoder_kills;
    n->starts_seen = s->decoder_starts;
    if (s->cues > n->prev.cues) {
        n->cue_at_ms = now;
        n->cue_holding = s->holding_alone || n->quiet_since_ms;
    }
    n->prev = *s;
}

void narrator_say(const narrator_t *n, const hand_status_t *s, uint64_t now, char *out, size_t len)
{
    const char *g = screen_grip(s);
    const int held = strcmp(g, "open") != 0;
    if (s->calibrating) {
        /* rest looks like open on the hand: the words are what tell them apart */
        if (!strcmp(s->prompt, "rest")) snprintf(out, len, "Relax your arm. Let it go loose.");
        else if (!held) snprintf(out, len, "Open your hand wide and hold it.");
        else snprintf(out, len, "Make a %s grip and hold it.", g);
        return;
    }
    size_t o = 0;
    if (n->quiet_since_ms) {
        const char *why;
        switch (cause_of(n, s)) {
        case CAUSE_KILLED_RESTARTED: why = "Hung decoder killed and restarted."; break;
        case CAUSE_KILLED: why = "Hung decoder killed."; break;
        case CAUSE_RESTARTED: why = "Decoder crashed; SLM restarted it."; break;
        default: why = "The decoder is quiet."; break;
        }
        o = (size_t)snprintf(out, len, "%s\n%s", held ? "Holding on its own." : "Open on its own.", why);
    } else if (n->back_at_ms && now - n->back_at_ms < 2500) {
        o = (size_t)snprintf(out, len, "%s answering again.%s", n->back_cause ? "New decoder" : "Decoder",
                             n->back_same_grip ? "\nThe hand never moved." : "");
    } else if (!s->decisions) {
        o = (size_t)snprintf(out, len, "Waiting for the first decision.");
    } else {
        /* one sentence per line ('\n'), so no line ends on a lone word when filmed */
        const double since = n->have && now >= n->grip_since_ms ? (double)(now - n->grip_since_ms) / 1000.0 : 0.0;
        const int sure = (int)lround(s->last_conf * 100.0);
        const char *said = s->last_cls;
        const int said_other = strcmp(said, g) && strcmp(said, "open") && strcmp(said, "rest") && strcmp(said, "none");
        if (held && said_other && s->last_conf >= 0.6) {
            o = (size_t)snprintf(out, len, "Held for %.1f s.\nDecoder says %s, %d%% sure.\nOnly \xe2\x80\x9copen\xe2\x80\x9d lets go.",
                                 since, said, sure);
        } else if (held && !strcmp(said, "rest")) {
            o = (size_t)snprintf(out, len, "Held for %.1f s.\nThe decoder reads rest, %d%% sure.", since, sure);
        } else if (held && strcmp(said, "none")) {
            o = (size_t)snprintf(out, len, "Held for %.1f s.\nThe decoder is %d%% sure of %s.", since, sure, said);
        } else if (held) {
            o = (size_t)snprintf(out, len, "Held for %.1f s.", since);
        } else {
            o = (size_t)snprintf(out, len, "Open for %.1f s. Nothing held.", since);
        }
    }
    if (o < len && n->cue_at_ms && now - n->cue_at_ms < 2500) {
        snprintf(out + o, len - o, "%s", n->cue_holding ? "\nOne buzz tells the wearer."
                                                        : "\nThree buzzes ask for a recalibration.");
    }
}

void narrator_asked(const hand_status_t *s, int asked, char *out, size_t len)
{
    out[0] = 0;
    if (s->recalibrate_suggested) {
        snprintf(out, len, "The fit is drifting. A two-minute calibration will help.");
        return;
    }
    if (asked < 0 || asked >= N_GRIPS || s->calibrating) {
        return;
    }
    const char *a = GRIPS[asked], *hand = screen_grip(s);
    if (!strcmp(a, "rest")) {
        if (!strcmp(hand, "open")) snprintf(out, len, "Asked to relax.");
        else snprintf(out, len, "Asked to relax. The %s grip stays.", hand);
    } else if (!strcmp(a, hand)) {
        snprintf(out, len, "Asked for %s, and in it.", a);
    } else if (!strcmp(a, "open")) {
        snprintf(out, len, "Asked for open. Still in %s.", hand);
    } else if (!strcmp(hand, "open")) {
        snprintf(out, len, "Asked for %s. Not closed yet.", a);
    } else {
        snprintf(out, len, "Asked for %s. Still in %s.", a, hand);
    }
}

void narrator_tally(const hand_status_t *s, char *out, size_t len)
{
    if (!s->decisions) {
        snprintf(out, len, "No decisions yet.");
        return;
    }
    char d[32], l[32], q[32];
    format_count(s->decisions, d, sizeof d);
    format_count(s->late, l, sizeof l);
    format_count(s->silences, q, sizeof q);
    size_t o = (size_t)snprintf(out, len, "%s %s so far, %s%s", d, s->decisions == 1 ? "decision" : "decisions",
                                s->late ? l : "none late", s->late ? " too late" : "");
    if (s->silences == 1 && o < len) {
        o += (size_t)snprintf(out + o, len - o, ", held on its own once");
    } else if (s->silences == 2 && o < len) {
        o += (size_t)snprintf(out + o, len - o, ", held on its own twice");
    } else if (s->silences && o < len) {
        o += (size_t)snprintf(out + o, len - o, ", held on its own %s times", q);
    }
    if (o < len) {
        snprintf(out + o, len - o, ".");
    }
}
