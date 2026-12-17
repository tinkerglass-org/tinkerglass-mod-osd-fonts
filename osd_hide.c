/*
 * osd_fonts, DJI's own OSD elements: hide the ones the `hide_*` settings name (osd_hide.h).
 *
 * The UI's main loop calls CoreRoot__DoesNeedUpdate once per round with its root view, as
 * core.display and the analog mod rely on; this part wraps it and, every third round, finds the
 * OSD view under the root and brings its listed children in line with the settings. Re-applying
 * every few rounds keeps an element hidden whatever the UI does with it meanwhile.
 *
 * Off (the default) the loop hook only counts rounds: nothing is looked up or touched. If a symbol
 * is missing (another firmware), the OSD is left alone.
 *
 * Threads: settings are read in init and on a change (loader threads) into an atomic bit set;
 * Embedded Wizard objects are touched only in the hook, on the UI thread.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <dlfcn.h>

#include "tg.h"
#include "osd_hide.h"

int osd_hide_init(const tg_host *host);
void osd_hide_changed(int what);

#define ANCESTOR 0x10   /* in a class's vmt, its ancestor's (libew_gls.so of fw 01.00.1600, as analog's stock_ui.c) */

static const tg_host *H;                /* NULL in processes where tg_mod_init never ran */
static unsigned g_want;                 /* bit k: HIDE[k] hidden; atomic */

/* UI thread only */
static int g_resolved, g_ok;
static void *g_vmt_osd, *g_vmt_group;
static void *g_root, *g_osd;
static hide_state g_s;
static hide_ops g_o;

static void *vmt_of(void *o) { return o ? *(void **)o : NULL; }

static int is_group(void *v) {
    for (void *c = vmt_of(v); c; c = *(void **)((char *)c + ANCESTOR))
        if (c == g_vmt_group) return 1;
    return 0;
}

static int resolve(void) {
    if (g_resolved) return g_ok;
    g_resolved = 1;
#define S(f, n) (*(void **)&(f) = dlsym(RTLD_DEFAULT, n))
    g_ok = S(g_o.count, "CoreGroup_CountViews") && S(g_o.at, "CoreGroup_GetViewAtIndex") &&
           S(g_o.get, "CoreGroup_OnGetOpacity") && S(g_o.set, "CoreGroup__OnSetOpacity") &&
           S(g_vmt_osd, "__vmt_DuOSDView") && S(g_vmt_group, "__vmt_CoreGroup");
#undef S
    g_o.is_group = is_group;
    for (int k = 0; k < HIDE_ELEMENTS; k++) {
        g_s.cls[k] = g_ok ? dlsym(RTLD_DEFAULT, HIDE[k].cls) : NULL;
        if (g_ok && !g_s.cls[k]) TG_LOG(H, TG_WARN, "%s: %s not found; that element stays", HIDE[k].key, HIDE[k].cls);
    }
    if (!g_ok) TG_LOG(H, TG_WARN, "UI symbols missing; DJI's OSD elements stay");
    return g_ok;
}

/* the OSD view is one child of the root, the same object for the UI's lifetime */
static void *osd_of(void *root) {
    if (root != g_root) {
        g_root = root;
        g_osd = NULL;
    }
    for (int i = 0, n = g_osd || !root ? 0 : g_o.count(root); i < n; i++) {
        void *v = g_o.at(root, i);
        if (vmt_of(v) == g_vmt_osd) g_osd = v;
    }
    return g_osd;
}

static void round_tick(void *root) {
    static unsigned round;
    if (++round % 3) return;
    unsigned want = __atomic_load_n(&g_want, __ATOMIC_ACQUIRE);
    if (!want && !hide_any(&g_s)) return;
    if (!resolve()) return;
    int was[HIDE_ELEMENTS];
    for (int k = 0; k < HIDE_ELEMENTS; k++) was[k] = g_s.view[k].s.suppressed;
    hide_tick(&g_s, &g_o, osd_of(root), want);
    for (int k = 0; k < HIDE_ELEMENTS; k++)
        if (was[k] != g_s.view[k].s.suppressed)
            TG_LOG(H, TG_INFO, "%s: %s", HIDE[k].key, g_s.view[k].s.suppressed ? "hidden" : "shown again");
}

__attribute__((visibility("default"))) int CoreRoot__DoesNeedUpdate(void *root) {
    static int (*real)(void *);
    if (!real) real = (int (*)(void *))dlsym(RTLD_NEXT, "CoreRoot__DoesNeedUpdate");
    if (__atomic_load_n(&H, __ATOMIC_ACQUIRE)) round_tick(root);
    return real ? real(root) : 0;
}

static void read_settings_of(const tg_host *h) {
    unsigned want = 0;
    for (int k = 0; k < HIDE_ELEMENTS; k++) {
        char v[8] = "0";
        h->cfg_get(NULL, HIDE[k].key, v, sizeof v);
        if (v[0] == '1') want |= 1u << k;
    }
    __atomic_store_n(&g_want, want, __ATOMIC_RELEASE);
    for (int k = 0; k < HIDE_ELEMENTS; k++)
        if (want & (1u << k)) TG_LOG(h, TG_INFO, "%s: on", HIDE[k].key);
}

int osd_hide_init(const tg_host *host) {
    read_settings_of(host);
    __atomic_store_n(&H, host, __ATOMIC_RELEASE);
    return 0;
}

/* live: the next round applies it */
void osd_hide_changed(int what) {
    const tg_host *h = __atomic_load_n(&H, __ATOMIC_ACQUIRE);
    if (h && (what & TG_CHANGED_CONFIG)) read_settings_of(h);
}
