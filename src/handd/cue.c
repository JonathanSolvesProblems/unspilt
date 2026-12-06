/* The wearer's cue: a small vibration motor on a Raspberry Pi GPIO, driven through the
 * quick start image's rpi_gpio resource manager (`/dev/gpio/N`, which takes "out", "on" and
 * "off" as text).
 *
 * The wearer cannot see the decoder, so the hand tells them, at the moment it happens:
 *   one 400 ms buzz   the hand has started holding on its own (the decoder went silent),
 *   three short buzzes the slow confidence average says the fit has drifted: recalibrate.
 *
 * This thread runs at low priority and only reads the status the control loop already
 * keeps, so the loop that moves the servos never waits on GPIO I/O. With no motor (pin -1)
 * the cues are still counted and logged, which is how they are checked without hardware. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "handd.h"

static int gpio_cmd(int pin, const char *cmd)
{
    char path[32];
    snprintf(path, sizeof path, "/dev/gpio/%d", pin);
    const int fd = open(path, O_WRONLY);
    if (fd < 0) {
        return -1;
    }
    const ssize_t n = write(fd, cmd, strlen(cmd));
    close(fd);
    return n == (ssize_t)strlen(cmd) ? 0 : -1;
}

static void buzz(int pin, int times, int on_ms)
{
    for (int i = 0; i < times; i++) {
        if (pin >= 0) {
            gpio_cmd(pin, "on");
        }
        usleep((useconds_t)on_ms * 1000u);
        if (pin >= 0) {
            gpio_cmd(pin, "off");
        }
        if (i + 1 < times) {
            usleep(150000);
        }
    }
}

static void count_cue(void)
{
    pthread_mutex_lock(&g_status_lock);
    g_status.cues++;
    pthread_mutex_unlock(&g_status_lock);
}

void *cue_thread(void *arg)
{
    int pin = (int)(intptr_t)arg;
    if (pin >= 0 && (gpio_cmd(pin, "out") != 0 || gpio_cmd(pin, "off") != 0)) {
        fprintf(stderr, "handd: cue: cannot drive /dev/gpio/%d; cues are counted only\n", pin);
        pin = -1;
    }
    int was_alone = 0, was_recal = 0;
    for (;;) {
        usleep(20000);
        pthread_mutex_lock(&g_status_lock);
        /* while calibrate shows prompts the decoder's decisions are ignored on purpose */
        const int alone = g_status.holding_alone && !g_status.calibrating;
        const int recal = hand_recal_suggested(&g_status);
        pthread_mutex_unlock(&g_status_lock);

        /* counted as the buzz starts, so /dev/hand (and the web view) report it while the
         * flag that caused it is still set */
        if (alone && !was_alone) {
            count_cue();
            fprintf(stderr, "handd: cue: holding on its own\n");
            buzz(pin, 1, 400);
        }
        if (recal && !was_recal) {
            count_cue();
            fprintf(stderr, "handd: cue: recalibration suggested\n");
            buzz(pin, 3, 120);
        }
        was_alone = alone;
        was_recal = recal;
    }
    return NULL;
}
