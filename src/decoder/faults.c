#include "faults.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int faults_load(fault_plan_t *p, const char *plan_path, const char *fired_path)
{
    memset(p, 0, sizeof *p);
    p->fired_path = fired_path;
    if (!plan_path) {
        return 0;
    }
    FILE *f = fopen(plan_path, "r");
    if (!f) {
        return -1;
    }
    char line[256];
    while (fgets(line, sizeof line, f) && p->count < (int)(sizeof p->f / sizeof p->f[0])) {
        if (line[0] == '#' || line[0] == '\n') {
            continue;
        }
        fault_t ft = { 0 };
        char kind[32] = { 0 };
        unsigned long es;
        int got = sscanf(line, "%lu %31s %d %d", &es, kind, &ft.n, &ft.ms);
        if (got < 2) {
            continue;
        }
        ft.end_sample = (uint32_t)es;
        if (!strcmp(kind, "crash")) {
            ft.kind = FAULT_CRASH;
        } else if (!strcmp(kind, "hang")) {
            ft.kind = FAULT_HANG;
        } else if (!strcmp(kind, "garbage") && got >= 3) {
            ft.kind = FAULT_GARBAGE;
        } else if (!strcmp(kind, "late") && got >= 4) {
            ft.kind = FAULT_LATE;
        } else {
            continue;
        }
        p->f[p->count++] = ft;
    }
    fclose(f);
    if (fired_path) {
        FILE *g = fopen(fired_path, "r");
        if (g) {
            unsigned long es;
            while (fscanf(g, "%lu", &es) == 1) {
                for (int i = 0; i < p->count; i++) {
                    if (p->f[i].end_sample == es) {
                        p->f[i].fired = 1;
                    }
                }
            }
            fclose(g);
        }
    }
    return p->count;
}

int faults_check(fault_plan_t *p, uint32_t end_sample)
{
    if (p->garbage_left > 0) {
        p->garbage_left--;
    }
    if (p->late_left > 0) {
        p->late_left--;
    }
    for (int i = 0; i < p->count; i++) {
        fault_t *ft = &p->f[i];
        /* fire at the first decision at or after the planned position, once */
        if (ft->fired || end_sample < ft->end_sample) {
            continue;
        }
        ft->fired = 1;
        if (p->fired_path) {
            FILE *g = fopen(p->fired_path, "a");
            if (g) {
                fprintf(g, "%u\n", ft->end_sample);
                fclose(g);
            }
        }
        if (ft->kind == FAULT_GARBAGE) {
            p->garbage_left = ft->n;
        } else if (ft->kind == FAULT_LATE) {
            p->late_left = ft->n;
            p->late_ms = ft->ms;
        }
        return ft->kind;
    }
    return FAULT_NONE;
}
