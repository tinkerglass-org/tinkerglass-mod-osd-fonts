/* Host driver for osd_fonts' hiding of DJI's OSD elements (osd_hide.h) over a fake OSD view with
 * three children: elem (HIDE[0]'s class, a group), other (another group) and plain (HIDE[0]'s
 * class, not a group). Every child starts at opacity 255. stdin, one command per line:
 *   tick <want>         one round with that bit set
 *   ui <child> <n>      the UI sets the child's opacity itself
 *   out <child>         the UI takes the child out of the OSD view; in <child> puts it back
 *   noclass             HIDE[0]'s class was not found
 *   noosd               the rounds that follow have no OSD view
 *   show                "elem=<n> other=<n> plain=<n> sets=<n> walks=<n>"
 *   keys                every HIDE key, one per line
 * SPDX-License-Identifier: AGPL-3.0-or-later */
#include <stdio.h>
#include <string.h>

#include "../osd_hide.h"

typedef struct {
    void *vmt;
    int opacity, group, in;
    const char *name;
} view;

static char class_elem, class_other;
static view v[3] = {
    { &class_elem, 255, 1, 1, "elem" },
    { &class_other, 255, 1, 1, "other" },
    { &class_elem, 255, 0, 1, "plain" },
};
static int sets, walks;
static char osd;

static view *in_osd(int i) {
    for (int k = 0; k < 3; k++)
        if (v[k].in && !i--) return &v[k];
    return NULL;
}
static int count(void *g) {
    (void)g;
    walks++;
    int n = 0;
    for (int k = 0; k < 3; k++) n += v[k].in;
    return n;
}
static void *at(void *g, int i) { (void)g; return in_osd(i); }
static int is_group(void *x) { return ((view *)x)->group; }
static int get(void *x) { return ((view *)x)->opacity; }
static void set(void *x, int o) { ((view *)x)->opacity = o; sets++; }

static view *named(const char *n) {
    for (int k = 0; k < 3; k++)
        if (!strcmp(v[k].name, n)) return &v[k];
    return NULL;
}

int main(void) {
    hide_state s = { .cls = { &class_elem } };
    hide_ops o = { count, at, is_group, get, set };
    void *root = &osd;
    char line[128], a[32];
    unsigned want;
    int n;
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "tick %u", &want) == 1) hide_tick(&s, &o, root, want);
        else if (sscanf(line, "ui %31s %d", a, &n) == 2 && named(a)) named(a)->opacity = n;
        else if (sscanf(line, "out %31s", a) == 1 && named(a)) named(a)->in = 0;
        else if (sscanf(line, "in %31s", a) == 1 && named(a)) named(a)->in = 1;
        else if (!strncmp(line, "noclass", 7)) s.cls[0] = NULL;
        else if (!strncmp(line, "noosd", 5)) root = NULL;
        else if (!strncmp(line, "show", 4))
            printf("elem=%d other=%d plain=%d sets=%d walks=%d\n", v[0].opacity, v[1].opacity, v[2].opacity, sets, walks);
        else if (!strncmp(line, "keys", 4))
            for (int k = 0; k < HIDE_ELEMENTS; k++) printf("%s\n", HIDE[k].key);
    }
    return 0;
}
