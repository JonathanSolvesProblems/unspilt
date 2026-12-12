/* Servo output through a PCA9685 (16-channel, 12-bit PWM) on the Pi's I2C bus, using QNX's
 * I2C resource manager (/dev/i2cN, DCMD_I2C_SEND / DCMD_I2C_SENDRECV), the same calls as
 * QNX's hardware-component-samples (Apache-2.0), common/rpi_i2c. */
#include "hand_output.h"
#include "unspilt.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __QNX__
#include <devctl.h>
#include <hw/i2c.h>
#endif

/* rest, open, power, tripod, pinch, lateral, point: generic defaults (1000 us = finger
 * straight, 2000 us = curled) for a hand with no config/grips.conf. Each real hand gets its
 * own measured table from that file (-G). "rest" is never commanded; it mirrors open. */
int hand_grip_us[7][HAND_SERVOS] = {
    /*            thumb  index middle ring  little thumbrot */
    /* rest    */ { 1000, 1000, 1000, 1000, 1000, 1000 },
    /* open    */ { 1000, 1000, 1000, 1000, 1000, 1000 },
    /* power   */ { 1800, 1950, 1950, 1950, 1950, 1700 },
    /* tripod  */ { 1650, 1700, 1700, 1950, 1950, 1900 },
    /* pinch   */ { 1650, 1750, 1000, 1000, 1000, 1900 },
    /* lateral */ { 1700, 1950, 1950, 1950, 1950, 1000 },
    /* point   */ { 1800, 1000, 1950, 1950, 1950, 1700 },
};

#define PCA_MODE1    0x00
#define PCA_MODE2    0x01
#define PCA_LED0     0x06
#define PCA_PRESCALE 0xFE
#define PCA_PERIOD_US 20000   /* 50 Hz */

static unsigned us_to_ticks(int us)
{
    return (unsigned)((long)us * 4096 / PCA_PERIOD_US);
}

#ifdef __QNX__
static int i2c_write(hand_out_t *h, const uint8_t *data, int len)
{
    struct {
        i2c_send_t hdr;
        uint8_t buf[32];
    } msg;
    if (len > (int)sizeof msg.buf) {
        return -1;
    }
    memset(&msg.hdr, 0, sizeof msg.hdr);
    msg.hdr.slave.addr = (uint32_t)h->addr;
    msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    msg.hdr.len = (uint32_t)len;
    msg.hdr.stop = 1;
    memcpy(msg.buf, data, (size_t)len);
    int err = devctl(h->fd, DCMD_I2C_SEND, &msg, sizeof msg.hdr + (size_t)len, NULL);
    if (err != EOK) {
        h->errors++;
        return -1;
    }
    return 0;
}

static int i2c_read_reg(hand_out_t *h, uint8_t reg, uint8_t *out, int len)
{
    struct {
        i2c_sendrecv_t hdr;
        uint8_t buf[32];
    } msg;
    if (len > (int)sizeof msg.buf) {
        return -1;
    }
    memset(&msg.hdr, 0, sizeof msg.hdr);
    msg.hdr.slave.addr = (uint32_t)h->addr;
    msg.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    msg.hdr.send_len = 1;
    msg.hdr.recv_len = (uint32_t)len;
    msg.hdr.stop = 1;
    msg.buf[0] = reg;
    int err = devctl(h->fd, DCMD_I2C_SENDRECV, &msg, sizeof msg.hdr + (size_t)len, NULL);
    if (err != EOK) {
        h->errors++;
        return -1;
    }
    memcpy(out, msg.buf, (size_t)len);
    return 0;
}
#else
static int i2c_write(hand_out_t *h, const uint8_t *d, int n) { (void)h; (void)d; (void)n; return -1; }
static int i2c_read_reg(hand_out_t *h, uint8_t r, uint8_t *o, int n) { (void)h; (void)r; (void)o; (void)n; return -1; }
#endif

int hand_out_open(hand_out_t *h, const char *kind, int bus, int addr)
{
    memset(h, 0, sizeof *h);
    h->grip = -1;
    h->fd = -1;
    if (strcmp(kind, "sim") == 0) {
        return 0;
    }
    if (strcmp(kind, "pca9685") != 0) {
        return -1;
    }
    char path[32];
    snprintf(path, sizeof path, "/dev/i2c%d", bus);
    h->fd = open(path, O_RDWR);
    if (h->fd < 0) {
        perror(path);
        return -1;
    }
    h->kind = 1;
    h->addr = addr;
    uint8_t mode1 = 0;
    int read_ok = 0;
    for (int i = 0; i < 3 && !read_ok; i++) {
        read_ok = i2c_read_reg(h, PCA_MODE1, &mode1, 1) == 0;
        if (!read_ok) {
            usleep(2000);
        }
    }
    if (!read_ok) {
        /* No answer from the board. Never initialise it blind: that would open a hand that
         * may be holding something. Fail, and let SLM start handd again. */
        close(h->fd);
        h->fd = -1;
        return -1;
    }
    if (!(mode1 & 0x10)) {
        /* Board already running (handd restarted): keep its outputs as they are.
         * Re-initialising would twitch every servo. */
        return 0;
    }
    const uint8_t sleep[] = { PCA_MODE1, 0x10 };
    const uint8_t pre[] = { PCA_PRESCALE, 121 };          /* 25 MHz / (4096 * 122) = 50 Hz */
    const uint8_t mode2[] = { PCA_MODE2, 0x04 };          /* totem-pole outputs */
    const uint8_t wake[] = { PCA_MODE1, 0x20 };           /* auto-increment, awake */
    if (i2c_write(h, sleep, 2) || i2c_write(h, pre, 2) || i2c_write(h, mode2, 2) ||
        i2c_write(h, wake, 2)) {
        return -1;
    }
    usleep(1000);
    return hand_out_set_grip(h, GRIP_OPEN);
}

int hand_out_set_grip(hand_out_t *h, int grip)
{
    if (grip < 0 || grip >= GRIP_COUNT) {
        return -1;
    }
    h->writes++;
    h->grip = grip;
    if (h->kind == 0) {
        return 0;
    }
    uint8_t buf[1 + 4 * HAND_SERVOS];
    buf[0] = PCA_LED0;
    for (int s = 0; s < HAND_SERVOS; s++) {
        unsigned off = us_to_ticks(hand_grip_us[grip][s]);
        buf[1 + 4 * s + 0] = 0;
        buf[1 + 4 * s + 1] = 0;
        buf[1 + 4 * s + 2] = (uint8_t)(off & 0xFF);
        buf[1 + 4 * s + 3] = (uint8_t)((off >> 8) & 0x0F);
    }
    return i2c_write(h, buf, (int)sizeof buf);
}

int hand_out_set_servo(hand_out_t *h, int servo, int us)
{
    if (servo < 0 || servo >= HAND_SERVOS || us < HAND_US_MIN || us > HAND_US_MAX) {
        return -1;
    }
    h->writes++;
    h->grip = -1;   /* no longer a known grip */
    if (h->kind == 0) {
        return 0;
    }
    const unsigned off = us_to_ticks(us);
    const uint8_t buf[5] = { (uint8_t)(PCA_LED0 + 4 * servo), 0, 0, (uint8_t)(off & 0xFF),
                             (uint8_t)((off >> 8) & 0x0F) };
    return i2c_write(h, buf, (int)sizeof buf);
}

int hand_grips_load(const char *path, char *err, int errlen)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, (size_t)errlen, "cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    int table[GRIP_COUNT][HAND_SERVOS];
    memcpy(table, hand_grip_us, sizeof table);
    char line[256];
    int n = 0, lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) {
            *hash = 0;
        }
        char name[32];
        int v[HAND_SERVOS], extra;
        int got = sscanf(line, "%31s %d %d %d %d %d %d %d", name, &v[0], &v[1], &v[2], &v[3], &v[4],
                         &v[5], &extra);
        if (got <= 0) {
            continue;   /* blank or comment */
        }
        if (got != 1 + HAND_SERVOS) {
            snprintf(err, (size_t)errlen, "%s:%d: want a grip name and %d pulse widths", path, lineno,
                     HAND_SERVOS);
            fclose(f);
            return -1;
        }
        int g = -1;
        for (int k = GRIP_OPEN; k < GRIP_COUNT; k++) {
            if (!strcmp(name, unspilt_grip_names[k])) {
                g = k;
            }
        }
        if (g < 0) {
            snprintf(err, (size_t)errlen, "%s:%d: no grip called '%s'", path, lineno, name);
            fclose(f);
            return -1;
        }
        for (int s = 0; s < HAND_SERVOS; s++) {
            if (v[s] < HAND_US_MIN || v[s] > HAND_US_MAX) {
                snprintf(err, (size_t)errlen, "%s:%d: %d us is outside %d to %d", path, lineno, v[s],
                         HAND_US_MIN, HAND_US_MAX);
                fclose(f);
                return -1;
            }
            table[g][s] = v[s];
            if (g == GRIP_OPEN) {
                table[GRIP_REST][s] = v[s];
            }
        }
        n++;
    }
    fclose(f);
    memcpy(hand_grip_us, table, sizeof table);
    return n;
}

void hand_grips_print(FILE *f)
{
    fprintf(f, "# Pulse widths in microseconds (%d to %d) for each grip, one servo per column:\n",
            HAND_US_MIN, HAND_US_MAX);
    fprintf(f, "# grip     thumb index middle ring little thumbrot\n");
    for (int g = GRIP_OPEN; g < GRIP_COUNT; g++) {
        fprintf(f, "%-8s", unspilt_grip_names[g]);
        for (int s = 0; s < HAND_SERVOS; s++) {
            fprintf(f, " %5d", hand_grip_us[g][s]);
        }
        fputc('\n', f);
    }
}

int hand_out_read_grip(hand_out_t *h)
{
    if (h->kind == 0) {
        return h->grip;
    }
    uint8_t regs[4 * HAND_SERVOS];
    if (i2c_read_reg(h, PCA_LED0, regs, (int)sizeof regs) != 0) {
        return -1;
    }
    int best = -1;
    long best_err = 0;
    for (int g = GRIP_OPEN; g < GRIP_COUNT; g++) {
        long err = 0;
        for (int s = 0; s < HAND_SERVOS; s++) {
            long off = regs[4 * s + 2] | ((regs[4 * s + 3] & 0x0F) << 8);
            long want = (long)us_to_ticks(hand_grip_us[g][s]);
            err += labs(off - want);
        }
        if (best < 0 || err < best_err) {
            best = g;
            best_err = err;
        }
    }
    return best_err <= 4 * HAND_SERVOS ? best : -1;
}
