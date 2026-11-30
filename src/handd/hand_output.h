/* The hand's motors: a PCA9685 servo board on I2C, or a simulated hand (QEMU, tests). */
#ifndef HAND_OUTPUT_H
#define HAND_OUTPUT_H

#include <stdio.h>

#define HAND_SERVOS 6   /* thumb flex, index, middle, ring, little, thumb rotation */
#define HAND_US_MIN 500
#define HAND_US_MAX 2500

typedef struct {
    int kind;           /* 0 sim, 1 pca9685 */
    int fd;
    int addr;
    int grip;           /* last grip written */
    unsigned writes, errors;
} hand_out_t;

/* kind: "sim" or "pca9685". bus: I2C bus number (/dev/i2cN). addr: 7-bit address. */
int  hand_out_open(hand_out_t *h, const char *kind, int bus, int addr);
int  hand_out_set_grip(hand_out_t *h, int grip);
/* After a restart: read the servo positions back from the board and return the grip they
 * match, so a restarted handd keeps holding what the hand holds. -1 if unknown. */
int  hand_out_read_grip(hand_out_t *h);

/* Pulse widths (microseconds) per grip and servo; tuned per hand in config. */
extern int hand_grip_us[7][HAND_SERVOS];

/* One servo straight to a pulse width (500 to 2500 us), for bring-up (handtest). */
int  hand_out_set_servo(hand_out_t *h, int servo, int us);

/* Replace pulse widths from a grips file, one line per grip:
 *   power  1800 1950 1950 1950 1950 1700     (thumb index middle ring little thumbrot)
 * '#' starts a comment; grips not listed keep their values; "open" also sets "rest".
 * Returns the number of grips read, or -1 with a reason in err (nothing changed then). */
int  hand_grips_load(const char *path, char *err, int errlen);
/* Write the current table in the same format (a starting point for a new hand). */
void hand_grips_print(FILE *f);

#endif
