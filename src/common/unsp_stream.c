#include "unsp_stream.h"
#include "unspilt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int unsp_load(const char *path, unsp_stream_t *s)
{
    memset(s, 0, sizeof *s);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return -1;
    }
    char magic[4];
    uint32_t hdr[4];
    int rc = -1;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "UNSP", 4) ||
        fread(hdr, sizeof hdr, 1, f) != 1 || fread(&s->volts_per_lsb, sizeof(double), 1, f) != 1) {
        goto out;
    }
    if (hdr[0] != 1 || hdr[1] == 0 || hdr[1] > UNSPILT_MAX_CH) {
        goto out;
    }
    s->n_ch = hdr[1];
    s->fs = hdr[2];
    s->n = hdr[3];
    size_t ns = (size_t)s->n * s->n_ch;
    s->samples = malloc(ns * sizeof *s->samples);
    s->truth = malloc(s->n);
    s->event = malloc(s->n);
    s->rep = malloc(s->n);
    if (!s->samples || !s->truth || !s->event || !s->rep ||
        fread(s->samples, sizeof *s->samples, ns, f) != ns ||
        fread(s->truth, 1, s->n, f) != s->n || fread(s->event, 1, s->n, f) != s->n ||
        fread(s->rep, 1, s->n, f) != s->n) {
        goto out;
    }
    rc = 0;
out:
    fclose(f);
    if (rc != 0) {
        unsp_free(s);
    }
    return rc;
}

int unsp_save(const char *path, const unsp_stream_t *s)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        return -1;
    }
    uint32_t hdr[4] = { 1, s->n_ch, s->fs, s->n };
    size_t ns = (size_t)s->n * s->n_ch;
    int ok = fwrite("UNSP", 1, 4, f) == 4 && fwrite(hdr, sizeof hdr, 1, f) == 1 &&
             fwrite(&s->volts_per_lsb, sizeof(double), 1, f) == 1 &&
             fwrite(s->samples, sizeof *s->samples, ns, f) == ns &&
             fwrite(s->truth, 1, s->n, f) == s->n && fwrite(s->event, 1, s->n, f) == s->n &&
             fwrite(s->rep, 1, s->n, f) == s->n;
    return fclose(f) == 0 && ok ? 0 : -1;
}

void unsp_free(unsp_stream_t *s)
{
    free(s->samples);
    free(s->truth);
    free(s->event);
    free(s->rep);
    memset(s, 0, sizeof *s);
}
