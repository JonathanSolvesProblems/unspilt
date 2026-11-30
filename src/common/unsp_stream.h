#ifndef UNSP_STREAM_H
#define UNSP_STREAM_H

#include <stdint.h>

/* A replay stream written by host/stream.py (.unsp). */
typedef struct {
    uint32_t n_ch, fs, n;
    double   volts_per_lsb;
    int16_t *samples;   /* n * n_ch, interleaved */
    uint8_t *truth;     /* n */
    uint8_t *event;     /* n */
    uint8_t *rep;       /* n */
} unsp_stream_t;

int  unsp_load(const char *path, unsp_stream_t *s);
int  unsp_save(const char *path, const unsp_stream_t *s);
void unsp_free(unsp_stream_t *s);

#endif
