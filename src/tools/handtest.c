/* handtest: bring up and tune the servo hand, with handd stopped. It drives the PCA9685
 * through the same code handd uses (src/handd/hand_output.c), so what it shows is what
 * handd will do.
 *
 *   handtest [-o pca9685|sim] [-b bus] [-a addr] [-G grips.conf] <command>
 *     table                      print the pulse widths in grips.conf format
 *     grip <name>                show a grip (open, power, tripod, pinch, lateral, point)
 *     cycle                      every grip in turn, 1.5 s each, then open
 *     servo <0-5> <us>           one servo to a pulse width (500 to 2500 us)
 *     sweep <0-5> [from] [to] [step]
 *                                one servo from -> to in steps, 0.4 s each, then back to
 *                                from (default 1000 2000 100): note where the finger is
 *                                straight and where it is fully curled
 *
 * Servos: 0 thumb flex, 1 index, 2 middle, 3 ring, 4 little, 5 thumb rotation.
 * Tuning: start from `handtest table > grips.conf`, adjust, check with `-G grips.conf grip
 * power`, then give handd the same file (-G).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "hand_output.h"
#include "unspilt.h"

static const char *const SERVO_NAMES[HAND_SERVOS] = { "thumb flex", "index", "middle", "ring",
                                                      "little", "thumb rotation" };

static int grip_by_name(const char *name)
{
    for (int g = GRIP_OPEN; g < GRIP_COUNT; g++) {
        if (!strcmp(name, unspilt_grip_names[g])) {
            return g;
        }
    }
    return -1;
}

static int usage(const char *p)
{
    fprintf(stderr, "usage: %s [-o pca9685|sim] [-b bus] [-a addr] [-G grips.conf] "
                    "table | grip <name> | cycle | servo <0-5> <us> | sweep <0-5> [from] [to] [step]\n", p);
    return 2;
}

int main(int argc, char **argv)
{
    const char *kind = "pca9685", *grips_path = NULL;
    int bus = 1, addr = 0x40, opt;
    while ((opt = getopt(argc, argv, "o:b:a:G:")) != -1) {
        switch (opt) {
        case 'o': kind = optarg; break;
        case 'b': bus = atoi(optarg); break;
        case 'a': addr = (int)strtol(optarg, NULL, 0); break;
        case 'G': grips_path = optarg; break;
        default: return usage(argv[0]);
        }
    }
    if (optind >= argc) {
        return usage(argv[0]);
    }
    if (grips_path) {
        char err[200];
        if (hand_grips_load(grips_path, err, (int)sizeof err) < 0) {
            fprintf(stderr, "handtest: %s\n", err);
            return 1;
        }
    }
    const char *cmd = argv[optind];
    if (!strcmp(cmd, "table")) {
        hand_grips_print(stdout);
        return 0;
    }
    hand_out_t h;
    if (hand_out_open(&h, kind, bus, addr) != 0) {
        fprintf(stderr, "handtest: cannot open the %s output (is handd running? stop it first)\n", kind);
        return 1;
    }
    const int sim = !strcmp(kind, "sim");
    if (!strcmp(cmd, "grip") && optind + 1 < argc) {
        const int g = grip_by_name(argv[optind + 1]);
        if (g < 0) {
            fprintf(stderr, "handtest: no grip called '%s'\n", argv[optind + 1]);
            return 2;
        }
        if (hand_out_set_grip(&h, g) != 0) {
            fprintf(stderr, "handtest: the board did not take it (I2C write failed)\n");
            return 1;
        }
        printf("%s:", unspilt_grip_names[g]);
        for (int s = 0; s < HAND_SERVOS; s++) {
            printf(" %d", hand_grip_us[g][s]);
        }
        printf(" us%s\n", sim ? " (sim)" : "");
        return 0;
    }
    if (!strcmp(cmd, "cycle")) {
        for (int g = GRIP_OPEN; g < GRIP_COUNT; g++) {
            printf("%s\n", unspilt_grip_names[g]);
            fflush(stdout);
            if (hand_out_set_grip(&h, g) != 0) {
                fprintf(stderr, "handtest: I2C write failed\n");
                return 1;
            }
            usleep(sim ? 1000 : 1500000);
        }
        hand_out_set_grip(&h, GRIP_OPEN);
        return 0;
    }
    if ((!strcmp(cmd, "servo") && optind + 2 < argc) || (!strcmp(cmd, "sweep") && optind + 1 < argc)) {
        const int s = atoi(argv[optind + 1]);
        if (s < 0 || s >= HAND_SERVOS) {
            fprintf(stderr, "handtest: servo is 0 to %d\n", HAND_SERVOS - 1);
            return 2;
        }
        if (!strcmp(cmd, "servo")) {
            const int us = atoi(argv[optind + 2]);
            if (hand_out_set_servo(&h, s, us) != 0) {
                fprintf(stderr, "handtest: %d us is outside %d to %d, or the I2C write failed\n", us,
                        HAND_US_MIN, HAND_US_MAX);
                return 1;
            }
            printf("%s: %d us%s\n", SERVO_NAMES[s], us, sim ? " (sim)" : "");
            return 0;
        }
        const int from = optind + 2 < argc ? atoi(argv[optind + 2]) : 1000;
        const int to = optind + 3 < argc ? atoi(argv[optind + 3]) : 2000;
        int step = optind + 4 < argc ? abs(atoi(argv[optind + 4])) : 100;
        if (step == 0) {
            step = 100;
        }
        const int dir = to >= from ? 1 : -1;
        for (int us = from; dir > 0 ? us <= to : us >= to; us += dir * step) {
            printf("%s: %d us\n", SERVO_NAMES[s], us);
            fflush(stdout);
            if (hand_out_set_servo(&h, s, us) != 0) {
                fprintf(stderr, "handtest: %d us refused (range %d to %d) or I2C write failed\n", us,
                        HAND_US_MIN, HAND_US_MAX);
                return 1;
            }
            usleep(sim ? 1000 : 400000);
        }
        hand_out_set_servo(&h, s, from);
        return 0;
    }
    return usage(argv[0]);
}
