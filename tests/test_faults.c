/* Fault plan parsing and firing: each fault fires once, at the first decision at or after
 * its position, survives a restart through the fired file, and garbage/late last exactly
 * n decisions. */
#include "faults.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int failures;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s (line %d)\n", what, __LINE__); failures++; } \
                            else printf("ok   %s\n", what); } while (0)

int main(void)
{
    char plan[] = "/tmp/unspilt_plan_XXXXXX";
    char fired[] = "/tmp/unspilt_fired_XXXXXX";
    int pf = mkstemp(plan), ff = mkstemp(fired);
    close(ff);
    unlink(fired);
    FILE *f = fdopen(pf, "w");
    fprintf(f, "# comment\n1000 crash\n2000 garbage 3\n3000 late 2 200\n4000 hang\nbogus line\n");
    fclose(f);

    fault_plan_t p;
    CHECK(faults_load(&p, plan, fired) == 4, "four faults parsed, comment and bogus line skipped");
    CHECK(faults_check(&p, 999) == FAULT_NONE, "nothing before the first position");
    CHECK(faults_check(&p, 1099) == FAULT_CRASH, "crash fires at the first decision after 1000");
    CHECK(faults_check(&p, 1199) == FAULT_NONE, "and only once");

    fault_plan_t q;
    faults_load(&q, plan, fired);
    CHECK(faults_check(&q, 1299) == FAULT_NONE, "a restarted decoder does not crash again");
    CHECK(faults_check(&q, 2000) == FAULT_GARBAGE && q.garbage_left == 3, "garbage fires with 3 decisions");
    faults_check(&q, 2100);
    CHECK(q.garbage_left == 2, "garbage counts down");
    faults_check(&q, 2200);
    faults_check(&q, 2300);
    CHECK(q.garbage_left == 0, "garbage lasts exactly 3 decisions");
    CHECK(faults_check(&q, 3000) == FAULT_LATE && q.late_left == 2 && q.late_ms == 200, "late fires with 2 x 200 ms");
    CHECK(faults_check(&q, 9999) == FAULT_HANG, "hang fires");
    CHECK(faults_check(&q, 9999) == FAULT_NONE, "every fault has fired once");

    unlink(plan);
    unlink(fired);
    printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
