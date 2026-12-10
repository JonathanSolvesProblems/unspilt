/* emgctl: steer and watch /dev/emg and /dev/hand from scripts.
 *
 *   emgctl info                     print /dev/emg's state as JSON
 *   emgctl start | pause            start or pause streaming (needs write access)
 *   emgctl wait-decoder [secs]      wait until /dev/hand reports a connected decoder
 *   emgctl wait-finished [secs]     wait until the replay stream has been played out
 *   emgctl levels [secs]            each sensor's level once a second, for wiring and placement
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "emg_dcmd.h"
#include "unspilt.h"

static int emg_info(emg_info_t *info)
{
    int fd = open("/dev/emg", O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    int err = devctl(fd, DCMD_EMG_INFO, info, sizeof *info, NULL);
    close(fd);
    return err == EOK ? 0 : -1;
}

static int hand_decoder_starts(void)
{
    char buf[900];
    int fd = open("/dev/hand", O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    buf[n] = 0;
    const char *p = strstr(buf, "\"decoder_starts\":");
    return p ? atoi(p + strlen("\"decoder_starts\":")) : -1;
}

static void nap_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s info|start|pause|wait-decoder [s]|wait-finished [s]|levels [s]\n", argv[0]);
        return 2;
    }
    const char *cmd = argv[1];
    long limit_ms = (argc > 2 ? atol(argv[2]) : 30) * 1000;
    if (!strcmp(cmd, "info")) {
        emg_info_t i;
        if (emg_info(&i) != 0) {
            perror("/dev/emg");
            return 1;
        }
        printf("{\"n_ch\":%u,\"fs\":%u,\"source\":%u,\"running\":%u,\"frames\":%llu,\"stream_len\":%llu,\"late_ticks\":%llu}\n",
               i.n_ch, i.fs, i.source, i.running, (unsigned long long)i.frames_total,
               (unsigned long long)i.stream_len, (unsigned long long)i.late_ticks);
        return 0;
    }
    if (!strcmp(cmd, "start") || !strcmp(cmd, "pause")) {
        int fd = open("/dev/emg", O_RDWR);
        if (fd < 0) {
            perror("/dev/emg");
            return 1;
        }
        int err = devctl(fd, !strcmp(cmd, "start") ? DCMD_EMG_START : DCMD_EMG_PAUSE, NULL, 0, NULL);
        close(fd);
        if (err != EOK) {
            fprintf(stderr, "emgctl: %s failed: %s\n", cmd, strerror(err));
            return 1;
        }
        return 0;
    }
    if (!strcmp(cmd, "wait-decoder")) {
        for (long t = 0; t < limit_ms; t += 50) {
            if (hand_decoder_starts() > 0) {
                return 0;
            }
            nap_ms(50);
        }
        fprintf(stderr, "emgctl: no decoder connected to handd\n");
        return 1;
    }
    if (!strcmp(cmd, "wait-finished")) {
        for (long t = 0; t < limit_ms; t += 200) {
            emg_info_t i;
            if (emg_info(&i) == 0 && i.running == 2) {
                return 0;
            }
            nap_ms(200);
        }
        fprintf(stderr, "emgctl: replay did not finish in time\n");
        return 1;
    }
    if (!strcmp(cmd, "levels")) {
        /* Bring-up: each sensor's mean level and peak-to-peak once a second, in mV. With
         * emgd -E (envelope boards) the mean rises when the muscle works; without it (raw
         * boards, offset removed) the mean stays near 0 and the peak-to-peak rises. A jumper
         * from a channel to 3.3 V reads about 3300 mV under -E: that checks the ADC wiring. */
        emg_info_t i;
        int fd = open("/dev/emg", O_RDONLY);
        if (fd < 0 || emg_info(&i) != 0) {
            perror("/dev/emg");
            return 1;
        }
        const double mv = i.volts_per_lsb * 1000.0;
        unspilt_frame_t fr[256];
        while (read(fd, fr, sizeof fr) > 0) {
            /* start from now, not from the backlog in emgd's ring */
        }
        printf("per sensor, each second: mean / peak-to-peak, mV (Ctrl-C stops)\n");
        for (long t = 0; t < limit_ms; t += 1000) {
            double sum[UNSPILT_MAX_CH] = { 0 };
            int16_t lo[UNSPILT_MAX_CH], hi[UNSPILT_MAX_CH];
            long n = 0;
            for (int k = 0; k < 50; k++) {
                nap_ms(20);
                ssize_t r;
                while ((r = read(fd, fr, sizeof fr)) > 0) {
                    for (size_t f = 0; f < (size_t)r / sizeof fr[0]; f++, n++) {
                        for (uint32_t c = 0; c < i.n_ch && c < UNSPILT_MAX_CH; c++) {
                            int16_t v = fr[f].ch[c];
                            sum[c] += v;
                            if (n == 0 || v < lo[c]) lo[c] = v;
                            if (n == 0 || v > hi[c]) hi[c] = v;
                        }
                    }
                }
            }
            if (n == 0) {
                printf("no samples this second (is emgd running? emgctl info)\n");
                continue;
            }
            for (uint32_t c = 0; c < i.n_ch && c < UNSPILT_MAX_CH; c++) {
                double mean = sum[c] / n * mv;
                printf("%u:%5.0f/%-5.0f", c + 1, (mean > -0.5 && mean < 0.5) ? 0.0 : mean, (hi[c] - lo[c]) * mv);
            }
            printf("\n");
            fflush(stdout);
        }
        close(fd);
        return 0;
    }
    fprintf(stderr, "emgctl: unknown command %s\n", cmd);
    return 2;
}
