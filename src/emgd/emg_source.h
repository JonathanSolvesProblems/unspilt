/* Where emgd's samples come from: a replay stream, or the MCP3208 on the Pi's SPI bus. */
#ifndef EMG_SOURCE_H
#define EMG_SOURCE_H

#include <stdint.h>

#include "unspilt.h"

typedef struct emg_source emg_source_t;

struct emg_source {
    uint32_t n_ch;
    uint32_t fs;
    double   volts_per_lsb;
    uint32_t kind;                 /* EMG_SOURCE_* */
    uint64_t length;               /* frames available (replay), 0 = endless */
    /* Fill one frame (index, channels, truth, event). Returns 0, or -1 when finished. */
    int  (*read_frame)(emg_source_t *src, uint64_t index, unspilt_frame_t *out);
    void (*close)(emg_source_t *src);
    void *priv;
};

int emg_source_replay_open(emg_source_t *src, const char *path, int loop);
int emg_source_mcp3208_open(emg_source_t *src, int spi_bus, int spi_dev, uint32_t n_ch,
                            uint32_t fs, double vref);

#endif
