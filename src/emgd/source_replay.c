/* Replay source: serves a .unsp stream (host/stream.py) frame by frame, in real time. */
#include "emg_source.h"
#include "emg_dcmd.h"
#include "unsp_stream.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    unsp_stream_t s;
    int loop;
} replay_t;

static int replay_read(emg_source_t *src, uint64_t index, unspilt_frame_t *out)
{
    replay_t *r = src->priv;
    uint64_t i = index;
    if (i >= r->s.n) {
        if (!r->loop) {
            return -1;
        }
        i %= r->s.n;
    }
    out->index = (uint32_t)index;
    out->n_ch = (uint16_t)r->s.n_ch;
    out->truth = r->s.truth[i];
    out->event = r->s.event[i];
    memcpy(out->ch, &r->s.samples[i * r->s.n_ch], r->s.n_ch * sizeof(int16_t));
    return 0;
}

static void replay_close(emg_source_t *src)
{
    replay_t *r = src->priv;
    unsp_free(&r->s);
    free(r);
    src->priv = NULL;
}

int emg_source_replay_open(emg_source_t *src, const char *path, int loop)
{
    replay_t *r = calloc(1, sizeof *r);
    if (!r || unsp_load(path, &r->s) != 0) {
        free(r);
        return -1;
    }
    r->loop = loop;
    memset(src, 0, sizeof *src);
    src->n_ch = r->s.n_ch;
    src->fs = r->s.fs;
    src->volts_per_lsb = r->s.volts_per_lsb;
    src->kind = EMG_SOURCE_REPLAY;
    src->length = loop ? 0 : r->s.n;
    src->read_frame = replay_read;
    src->close = replay_close;
    src->priv = r;
    return 0;
}
