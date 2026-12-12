/* Pre-registered behaviours of the grip controller. Each case is something the hand must
 * or must not do; they were written before the fault runs and are not tuned to them. */
#include "grip_controller.h"
#include "unspilt.h"

#include <stdio.h>

static int failures;

#define CHECK(cond, what)                                                       \
    do {                                                                        \
        if (!(cond)) {                                                          \
            printf("FAIL %s (line %d)\n", what, __LINE__);                      \
            failures++;                                                         \
        } else {                                                                \
            printf("ok   %s\n", what);                                          \
        }                                                                       \
    } while (0)

static int feed(grip_ctrl_t *g, int cls, double conf, int on_time, int times)
{
    int moved = 0;
    for (int i = 0; i < times; i++) {
        moved += grip_ctrl_step(g, cls, conf, on_time);
    }
    return moved;
}

int main(void)
{
    grip_ctrl_t g;

    /* the rule's shape, at fixed settings (2 to close, 4 to let go, 0.6 / 0.7) */
    grip_ctrl_init(&g, 2, 4, 0.6, 0.7, GRIP_OPEN);
    CHECK(feed(&g, GRIP_POWER, 0.9, 1, 1) == 0 && g.grip == GRIP_OPEN,
          "one confident power decision does not close the hand");
    CHECK(feed(&g, GRIP_POWER, 0.9, 1, 1) == 1 && g.grip == GRIP_POWER,
          "two agreeing power decisions close it into power");

    CHECK(feed(&g, GRIP_PINCH, 0.99, 1, 20) == 0 && g.grip == GRIP_POWER,
          "a closed hand never switches grip, however confident the decoder");
    CHECK(feed(&g, GRIP_REST, 0.99, 1, 20) == 0 && g.grip == GRIP_POWER,
          "rest holds the grip");
    CHECK(feed(&g, GRIP_OPEN, 0.9, 1, 3) == 0 && g.grip == GRIP_POWER,
          "three open decisions do not let go");
    CHECK(feed(&g, GRIP_OPEN, 0.9, 1, 1) == 1 && g.grip == GRIP_OPEN,
          "the fourth agreeing open decision lets go");

    grip_ctrl_reset(&g, GRIP_POWER);
    CHECK(feed(&g, GRIP_OPEN, 0.9, 0, 50) == 0 && g.grip == GRIP_POWER,
          "late open decisions never let go");
    CHECK(feed(&g, -1, 0.0, 1, 50) == 0 && g.grip == GRIP_POWER,
          "no decisions at all (decoder dead) keep the grip");
    CHECK(feed(&g, GRIP_OPEN, 0.69, 1, 50) == 0 && g.grip == GRIP_POWER,
          "open below 0.7 confidence never lets go");

    grip_ctrl_reset(&g, GRIP_POWER);
    feed(&g, GRIP_OPEN, 0.9, 1, 3);
    feed(&g, GRIP_REST, 0.9, 1, 1);
    CHECK(feed(&g, GRIP_OPEN, 0.9, 1, 3) == 0 && g.grip == GRIP_POWER,
          "an interrupted run of open decisions starts counting again");

    grip_ctrl_reset(&g, GRIP_POWER);
    feed(&g, GRIP_OPEN, 0.9, 1, 3);
    feed(&g, GRIP_OPEN, 0.9, 0, 1);
    CHECK(feed(&g, GRIP_OPEN, 0.9, 1, 3) == 0 && g.grip == GRIP_POWER,
          "one late decision inside a run of opens restarts the count");

    grip_ctrl_reset(&g, GRIP_OPEN);
    feed(&g, GRIP_TRIPOD, 0.9, 1, 1);
    CHECK(feed(&g, GRIP_PINCH, 0.9, 1, 1) == 0 && g.grip == GRIP_OPEN,
          "two different grips in a row do not close the hand");
    CHECK(feed(&g, GRIP_POWER, 0.59, 1, 10) == 0 && g.grip == GRIP_OPEN,
          "grips below 0.6 confidence never close the hand");
    CHECK(feed(&g, 99, 0.99, 1, 10) == 0 && g.grip == GRIP_OPEN,
          "an out-of-range class (garbage from a broken decoder) is ignored");

    /* the settings the hand ships with (grip_ctrl_default: 4 to close, 6 to let go, 0.6 / 0.6) */
    grip_ctrl_default(&g);
    CHECK(feed(&g, GRIP_POWER, 0.9, 1, 3) == 0 && feed(&g, GRIP_POWER, 0.9, 1, 1) == 1 && g.grip == GRIP_POWER,
          "as shipped: the fourth agreeing decision closes the hand");
    CHECK(feed(&g, GRIP_OPEN, 0.9, 1, 5) == 0 && feed(&g, GRIP_OPEN, 0.9, 1, 1) == 1 && g.grip == GRIP_OPEN,
          "as shipped: the sixth agreeing open decision lets go");

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
