/* Checks for the words on Unspilt's own screen (src/screen/narrate.c): the /dev/hand line
 * parses, and each moment of the demo gets the sentence the web view would say. */
#include <stdio.h>
#include <string.h>

#include "narrate.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define SAYS(n, s, t, want) do { char b_[400]; narrator_say(n, s, t, b_, sizeof b_); \
    if (strcmp(b_, want)) { printf("FAIL %s:%d said \"%s\", want \"%s\"\n", __FILE__, __LINE__, b_, want); fails++; } } while (0)

/* A line exactly as src/handd/status.c prints it. */
static const char *LINE =
    "{\"grip\":\"power\",\"grip_index\":2,\"last_cls\":\"power\",\"last_conf\":0.912,"
    "\"last_end_sample\":40100,\"decisions\":2208,\"late\":0,\"moves\":31,"
    "\"silences\":3,\"decoder_kills\":1,\"decoder_starts\":2,\"decoder_pid\":4100,"
    "\"holding_alone\":false,\"ms_since_decision\":12,"
    "\"calibrating\":false,\"confidence_avg\":0.871,\"recalibrate_suggested\":false,"
    "\"cues\":1,\"uptime_ms\":90000,\"output_errors\":0,\"output\":\"pca9685\"}\n";

int main(void)
{
    hand_status_t s;
    CHECK(hand_status_parse(LINE, &s) == 0);
    CHECK(s.valid && !strcmp(s.grip, "power") && !strcmp(s.last_cls, "power"));
    CHECK(s.decisions == 2208 && s.silences == 3 && s.decoder_kills == 1 && s.decoder_starts == 2);
    CHECK(s.cues == 1 && s.decoder_pid == 4100 && !s.holding_alone && s.ms_since_decision == 12);
    CHECK(s.last_conf > 0.911 && s.last_conf < 0.913);
    CHECK(hand_status_parse("null", &s) == -1);
    CHECK(hand_status_parse("{\"grip\":\"power\"}", &s) == -1);   /* a cut line is not a status */

    char b[200];
    format_count(1234567, b, sizeof b);
    CHECK(!strcmp(b, "1,234,567"));
    format_count(999, b, sizeof b);
    CHECK(!strcmp(b, "999"));

    /* holding power, then the decoder hangs, is killed, and a new one answers */
    narrator_t n;
    narrator_init(&n);
    hand_status_parse(LINE, &s);
    narrator_update(&n, &s, 1000);
    SAYS(&n, &s, 3000, "Held for 2.0 s.\nThe decoder is 91% sure of power.");
    hand_status_t q = s;
    q.holding_alone = 1;
    q.ms_since_decision = 30;
    narrator_update(&n, &q, 3100);
    SAYS(&n, &q, 3100, "Holding on its own.\nThe decoder is quiet.");
    q.decoder_kills = 2;
    narrator_update(&n, &q, 3500);
    SAYS(&n, &q, 3500, "Holding on its own.\nHung decoder killed.");
    q.decoder_starts = 3;
    narrator_update(&n, &q, 3600);
    SAYS(&n, &q, 3600, "Holding on its own.\nHung decoder killed and restarted.");
    hand_status_t r = q;
    r.holding_alone = 0;
    narrator_update(&n, &r, 3700);
    SAYS(&n, &r, 3800, "New decoder answering again.\nThe hand never moved.");
    SAYS(&n, &r, 6300, "Held for 5.3 s.\nThe decoder is 91% sure of power.");
    CHECK(n.n_events == 2 && n.event_kind[0] == 1 && n.event_kind[1] == 2);

    /* a crash SLM repairs between two looks still says a new decoder came */
    hand_status_t c = r;
    c.decoder_starts = 4;
    narrator_update(&n, &c, 7000);
    SAYS(&n, &c, 7100, "New decoder answering again.\nThe hand never moved.");

    /* the wearer's buzz is said while it buzzes */
    hand_status_t z = c;
    z.holding_alone = 1;
    z.cues = 2;
    narrator_update(&n, &z, 9000);
    SAYS(&n, &z, 9100, "Holding on its own.\nThe decoder is quiet.\nOne buzz tells the wearer.");

    /* the decoder disagrees while the hand holds */
    narrator_init(&n);
    hand_status_parse(LINE, &s);
    snprintf(s.last_cls, sizeof s.last_cls, "pinch");
    s.last_conf = 0.71;
    narrator_update(&n, &s, 0);
    SAYS(&n, &s, 1400, "Held for 1.4 s.\nDecoder says pinch, 71% sure.\nOnly \xe2\x80\x9copen\xe2\x80\x9d lets go.");
    /* the arm relaxes: rest keeps the grip, and the screen says what the decoder reads */
    snprintf(s.last_cls, sizeof s.last_cls, "rest");
    s.last_conf = 1.0;
    SAYS(&n, &s, 1500, "Held for 1.5 s.\nThe decoder reads rest, 100% sure.");

    /* open, and calibrating */
    snprintf(s.grip, sizeof s.grip, "rest");
    narrator_init(&n);
    narrator_update(&n, &s, 0);
    SAYS(&n, &s, 2000, "Open for 2.0 s. Nothing held.");
    s.calibrating = 1;
    snprintf(s.grip, sizeof s.grip, "point");
    snprintf(s.prompt, sizeof s.prompt, "point");
    SAYS(&n, &s, 2000, "Make a point grip and hold it.");
    /* rest is shown as the open hand, and must not read as "open" */
    snprintf(s.grip, sizeof s.grip, "open");
    snprintf(s.prompt, sizeof s.prompt, "rest");
    SAYS(&n, &s, 2000, "Relax your arm. Let it go loose.");
    snprintf(s.prompt, sizeof s.prompt, "open");
    SAYS(&n, &s, 2000, "Open your hand wide and hold it.");
    s.calibrating = 0;
    s.prompt[0] = '\0';

    /* what the person was asked for */
    hand_status_parse(LINE, &s);
    narrator_asked(&s, 2, b, sizeof b);
    CHECK(!strcmp(b, "Asked for power, and in it."));
    narrator_asked(&s, 0, b, sizeof b);
    CHECK(!strcmp(b, "Asked to relax. The power grip stays."));
    narrator_asked(&s, 4, b, sizeof b);
    CHECK(!strcmp(b, "Asked for pinch. Still in power."));
    narrator_asked(&s, 255, b, sizeof b);
    CHECK(!strcmp(b, ""));
    narrator_asked(&s, -1, b, sizeof b);
    CHECK(!strcmp(b, ""));

    narrator_tally(&s, b, sizeof b);
    CHECK(!strcmp(b, "2,208 decisions so far, none late, held on its own 3 times."));
    s.silences = 1;
    narrator_tally(&s, b, sizeof b);
    CHECK(!strcmp(b, "2,208 decisions so far, none late, held on its own once."));

    printf("test_screen: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
