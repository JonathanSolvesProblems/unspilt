/* Unspilt: shared constants and the messages that pass between the processes.
 *
 *   emgd  --(/dev/emg records, pulse when new data)-->  decoder
 *   decoder --(MsgSend: unspilt_decision_t)-->  handd  --(I2C)-->  PCA9685  -->  servos
 *
 * handd owns the hand. It acts only on decisions that arrive inside the deadline, and
 * otherwise keeps the grip it has. The decoder can crash, hang or talk nonsense; the hand
 * still holds.
 */
#ifndef UNSPILT_H
#define UNSPILT_H

#include <stdint.h>

#define UNSPILT_MAX_CH      16
#define UNSPILT_MAX_CLS     8
#define UNSPILT_MAX_WIN     1024

/* Grip indices (same order as host/ninapro.py GRIP_ORDER). */
enum {
    GRIP_REST = 0,
    GRIP_OPEN = 1,
    GRIP_POWER = 2,
    GRIP_TRIPOD = 3,
    GRIP_PINCH = 4,
    GRIP_LATERAL = 5,
    GRIP_POINT = 6,
    GRIP_COUNT = 7
};

extern const char *const unspilt_grip_names[GRIP_COUNT];

/* One sample frame as /dev/emg hands it out. */
typedef struct {
    uint32_t index;          /* sample number since emgd started (or in the stream) */
    uint8_t  truth;          /* replay only: grip the wearer was asked for, 255 other */
    uint8_t  event;          /* replay only: 0, or 1 + grip the test harness sets */
    uint16_t n_ch;
    uint64_t t_ready_ns;     /* CLOCK_MONOTONIC when emgd made this frame readable */
    int16_t  ch[UNSPILT_MAX_CH];
} unspilt_frame_t;

/* decoder -> handd */
#define UNSPILT_MSG_DECISION  0x5501
#define UNSPILT_MSG_HELLO     0x5502
/* calibrate -> handd: show a grip on the hand (grip -1 ends calibration). handd refuses
 * it from the decoder's process, and ignores decoder decisions while calibrating. */
#define UNSPILT_MSG_SHOW      0x5503
/* decoder -> handd, a bare uint16_t: "running, but no samples to decide on". Sent when the
 * decoder has sent nothing for UNSPILT_ALIVE_MS (sensor stream paused, finished or
 * stalled). handd still holds on its own, but kills only a decoder that stops answering. */
#define UNSPILT_MSG_ALIVE     0x5504
#define UNSPILT_ALIVE_MS      50

typedef struct {
    uint16_t type;           /* UNSPILT_MSG_SHOW */
    uint16_t pad;
    int32_t  grip;
} unspilt_show_t;

typedef struct {
    uint16_t type;           /* UNSPILT_MSG_DECISION */
    uint16_t pad;
    int32_t  cls;            /* grip index, or -1 for "no decision" */
    double   conf;
    uint32_t end_sample;     /* last sample of the window */
    uint8_t  reset_grip;     /* 0, or 1 + grip: replay harness event inside this step */
    uint8_t  pad2[3];
    uint64_t t_ready_ns;     /* when the window's last sample became readable */
    uint64_t t_sent_ns;      /* when the decoder sent this */
} unspilt_decision_t;

typedef struct {
    int32_t  grip;           /* hand grip after handling the decision */
    int32_t  changed;
    int32_t  on_time;
} unspilt_decision_reply_t;

/* The name handd registers with name_attach(). */
#define UNSPILT_HAND_NAME "unspilt_hand"

#endif
