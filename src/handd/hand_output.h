/* The hand's motors: a PCA9685 servo board on I2C, or a simulated hand (QEMU, tests). */
#ifndef HAND_OUTPUT_H
#define HAND_OUTPUT_H

#define HAND_SERVOS 6   /* thumb flex, index, middle, ring, little, thumb rotation */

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

#endif
