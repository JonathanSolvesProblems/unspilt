/* devctl() commands understood by /dev/emg (emgd). */
#ifndef EMG_DCMD_H
#define EMG_DCMD_H

#include <stdint.h>
#ifdef __QNX__
#include <devctl.h>
#endif

typedef struct {
    uint32_t n_ch;
    uint32_t fs;
    double   volts_per_lsb;
    uint32_t source;          /* EMG_SOURCE_* */
    uint32_t running;         /* 0 paused, 1 streaming, 2 replay finished */
    uint64_t frames_total;    /* frames produced since start */
    uint64_t stream_len;      /* replay: frames in the stream, else 0 */
    uint64_t late_ticks;      /* acquisition ticks that ran more than 1 ms late */
} emg_info_t;

enum { EMG_SOURCE_REPLAY = 1, EMG_SOURCE_MCP3208 = 2 };

#ifdef __QNX__
#define DCMD_EMG_INFO   __DIOF(_DCMD_MISC, 0x51, emg_info_t)
#define DCMD_EMG_START  __DION(_DCMD_MISC, 0x52)
#define DCMD_EMG_PAUSE  __DION(_DCMD_MISC, 0x53)
#endif

#endif
