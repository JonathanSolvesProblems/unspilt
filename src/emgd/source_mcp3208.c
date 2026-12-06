/* Live source: 8 EMG sensors on an MCP3208 (12-bit) or MCP3008 (10-bit) ADC, on the
 * Raspberry Pi's SPI bus through QNX's io-spi (/dev/io-spi/spiB/devD).
 *
 * Each frame reads every channel once (one 3-byte exchange per channel). Two kinds of sensor:
 *  - raw EMG on a DC bias (OYMotion: 1.5 V): a slow per-channel average removes the bias, so
 *    the decoder sees the same zero-mean signal shape as the recordings it learned from;
 *  - envelope sensors (Muscle Sensor V3 type, UNSPILT_EMG_ENVELOPE set, emgd -E): the level
 *    itself is the signal, so nothing is removed. A 1 s average would erase a held grip.
 * SPI calls follow QNX's hardware-component-samples (Apache-2.0), common/rpi_spi. */
#include "emg_source.h"
#include "emg_dcmd.h"

#ifdef __QNX__
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <hw/io-spi.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DC_SHIFT 10  /* bias tracker time constant: 1024 frames (about 1 s at 1 kHz) */

typedef struct {
    int fd;
    int bits;                       /* 12 for MCP3208, 10 for MCP3008 */
    int envelope;                   /* sensors output an envelope: keep the level */
    int32_t dc[UNSPILT_MAX_CH];     /* bias estimate, in counts << DC_SHIFT */
    int primed;
    struct {
        spi_xchng_t hdr;            /* nbytes, then the bytes: spi_xchng_t ends in data[0] */
        uint8_t data[3];
    } x;
} mcp_t;

/* the three bytes must sit where io-spi reads spi_xchng_t.data */
_Static_assert(offsetof(mcp_t, x.data) - offsetof(mcp_t, x) == offsetof(spi_xchng_t, data),
               "exchange bytes must follow nbytes");

static int mcp_read_channel(mcp_t *m, int ch, int *value)
{
    if (m->bits == 12) {
        m->x.data[0] = (uint8_t)(0x06 | ((ch >> 2) & 0x01));   /* start + single-ended */
        m->x.data[1] = (uint8_t)((ch & 0x03) << 6);
    } else {
        m->x.data[0] = 0x01;                                     /* start */
        m->x.data[1] = (uint8_t)((0x08 | ch) << 4);              /* single-ended + channel */
    }
    m->x.data[2] = 0;
    m->x.hdr.nbytes = 3;
    /* header plus the bytes, as QNX's rpi_spi sample sends it (not the padded struct size) */
    int err = devctl(m->fd, DCMD_SPI_DATA_XCHNG, &m->x, sizeof(spi_xchng_t) + sizeof m->x.data, NULL);
    if (err != EOK) {
        return -1;
    }
    *value = m->bits == 12 ? ((m->x.data[1] & 0x0F) << 8) | m->x.data[2]
                           : ((m->x.data[1] & 0x03) << 8) | m->x.data[2];
    return 0;
}

static int mcp_read(emg_source_t *src, uint64_t index, unspilt_frame_t *out)
{
    mcp_t *m = src->priv;
    out->index = (uint32_t)index;
    out->n_ch = (uint16_t)src->n_ch;
    out->truth = 255;
    out->event = 0;
    for (uint32_t c = 0; c < src->n_ch; c++) {
        int v;
        if (mcp_read_channel(m, (int)c, &v) != 0) {
            return -1;
        }
        int centred = v;
        if (!m->envelope) {
            if (!m->primed) {
                m->dc[c] = v << DC_SHIFT;
            }
            m->dc[c] += v - (m->dc[c] >> DC_SHIFT);
            centred = v - (m->dc[c] >> DC_SHIFT);
        }
        /* scale to about +-16k (raw) or 0 to 32k (envelope); both fit int16 */
        out->ch[c] = (int16_t)(centred * (m->bits == 12 ? 8 : 32));
    }
    m->primed = 1;
    return 0;
}

static void mcp_close(emg_source_t *src)
{
    mcp_t *m = src->priv;
    if (m) {
        close(m->fd);
        free(m);
    }
    src->priv = NULL;
}

int emg_source_mcp3208_open(emg_source_t *src, int spi_bus, int spi_dev, uint32_t n_ch,
                            uint32_t fs, double vref)
{
    char path[64];
    snprintf(path, sizeof path, "/dev/io-spi/spi%d/dev%d", spi_bus, spi_dev);
    mcp_t *m = calloc(1, sizeof *m);
    if (!m) {
        return -1;
    }
    m->bits = getenv("UNSPILT_MCP3008") ? 10 : 12;
    m->envelope = getenv("UNSPILT_EMG_ENVELOPE") != NULL;
    m->fd = open(path, O_RDWR);
    if (m->fd < 0) {
        perror(path);
        free(m);
        return -1;
    }
    spi_cfg_t cfg = {
        .mode = SPI_MODE_BODER_MSB | SPI_MODE_WORD_WIDTH_8 | SPI_MODE_CPHA_0,
        .clock_rate = 1000000,  /* MCP3208 at 3.3 V: up to about 1 MHz */
    };
    if (devctl(m->fd, DCMD_SPI_SET_CONFIG, &cfg, sizeof cfg, NULL) != EOK) {
        fprintf(stderr, "emgd: SPI configure failed on %s\n", path);
        close(m->fd);
        free(m);
        return -1;
    }
    memset(src, 0, sizeof *src);
    src->n_ch = n_ch > UNSPILT_MAX_CH ? UNSPILT_MAX_CH : n_ch;
    if (src->n_ch > 8) {
        src->n_ch = 8;
    }
    src->fs = fs;
    src->volts_per_lsb = vref / (1 << m->bits) / (m->bits == 12 ? 8 : 32);
    src->kind = EMG_SOURCE_MCP3208;
    src->length = 0;
    src->read_frame = mcp_read;
    src->close = mcp_close;
    src->priv = m;
    return 0;
}

#else  /* not QNX: the live source exists only on the target */

int emg_source_mcp3208_open(emg_source_t *src, int spi_bus, int spi_dev, uint32_t n_ch,
                            uint32_t fs, double vref)
{
    (void)src; (void)spi_bus; (void)spi_dev; (void)n_ch; (void)fs; (void)vref;
    return -1;
}

#endif
