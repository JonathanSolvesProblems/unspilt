/* The grips file handd and handtest read (-G): what it changes, and that a bad file changes
 * nothing. Run from the repository root (writes scratch files under build/host/). */
#include "hand_output.h"
#include "unspilt.h"

#include <stdio.h>
#include <string.h>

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

static const char *write_file(const char *name, const char *text)
{
    static char path[128];
    snprintf(path, sizeof path, "build/host/%s", name);
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
    return path;
}

int main(void)
{
    int built_in[GRIP_COUNT][HAND_SERVOS];
    memcpy(built_in, hand_grip_us, sizeof built_in);
    char err[200];

    int n = hand_grips_load(write_file("g1.conf", "# tuned\n\npower 1700 1900 1900 1900 1900 1600  # firmer\n"),
                            err, (int)sizeof err);
    CHECK(n == 1, "one grip line read, comments and blank lines skipped");
    CHECK(hand_grip_us[GRIP_POWER][0] == 1700 && hand_grip_us[GRIP_POWER][5] == 1600, "power takes the new widths");
    CHECK(!memcmp(hand_grip_us[GRIP_PINCH], built_in[GRIP_PINCH], sizeof built_in[0]), "grips not listed keep theirs");

    n = hand_grips_load(write_file("g2.conf", "open 1100 1100 1100 1100 1100 1100\n"), err, (int)sizeof err);
    CHECK(n == 1 && hand_grip_us[GRIP_REST][2] == 1100, "open also sets rest (rest mirrors open)");

    int before[GRIP_COUNT][HAND_SERVOS];
    memcpy(before, hand_grip_us, sizeof before);
    n = hand_grips_load(write_file("g3.conf", "power 1000 1000 1000 1000 1000 1000\nfist 1 2 3 4 5 6\n"), err, (int)sizeof err);
    CHECK(n < 0 && strstr(err, "fist"), "an unknown grip name is refused, with the reason");
    CHECK(!memcmp(before, hand_grip_us, sizeof before), "a refused file changes nothing, not even its good lines");

    n = hand_grips_load(write_file("g4.conf", "point 1800 1000 1950 1950 1950 3000\n"), err, (int)sizeof err);
    CHECK(n < 0 && !memcmp(before, hand_grip_us, sizeof before), "a pulse width outside 500 to 2500 us is refused");

    n = hand_grips_load(write_file("g5.conf", "tripod 1650 1700 1700\n"), err, (int)sizeof err);
    CHECK(n < 0, "a line with too few widths is refused");

    n = hand_grips_load("build/host/no-such-file.conf", err, (int)sizeof err);
    CHECK(n < 0 && !memcmp(before, hand_grip_us, sizeof before), "a missing file is reported and changes nothing");

    FILE *f = fopen("build/host/g6.conf", "w");
    hand_grips_print(f);
    fclose(f);
    memcpy(hand_grip_us, built_in, sizeof built_in);
    n = hand_grips_load("build/host/g6.conf", err, (int)sizeof err);
    CHECK(n == GRIP_COUNT - 1 && !memcmp(before, hand_grip_us, sizeof before), "the printed table reads back to the same table");

    n = hand_grips_load("config/grips.conf", err, (int)sizeof err);
    CHECK(n == GRIP_COUNT - 1, "config/grips.conf reads, with all six grips");

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
