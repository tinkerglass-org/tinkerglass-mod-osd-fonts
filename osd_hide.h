/*
 * osd_fonts, DJI's own OSD elements: which children of the OSD view (DuOSDView) a setting hides,
 * and the round that hides them.
 *
 * An element is one child of the OSD view, found by its exact class. It is hidden through its
 * opacity only, with core.display's bgsupp.h (as the analog mod does for the OSD while the radio is
 * analog): its visibility is the UI's own state, and the UI keeps setting it. A setting turned off
 * restores the opacity the element had, or the one the UI set meanwhile.
 *
 * Warnings, obstacle avoidance and notifications are not listed. Header-only so a host test can
 * drive it.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef OSD_HIDE_H
#define OSD_HIDE_H

#include "../../device/core/display/bgsupp.h"

/* the setting, and the element's class in libew_gls.so (fw 01.00.1600); a direct child of DuOSDView */
typedef struct {
    const char *key;
    const char *cls;
} hide_element;

static const hide_element HIDE[] = {
    { "hide_aircraft_battery", "__vmt_DuOSDUavBatteryGroup" },
};
#define HIDE_ELEMENTS ((int)(sizeof HIDE / sizeof HIDE[0]))

typedef struct {
    int (*count)(void *group);
    void *(*at)(void *group, int i);
    int (*is_group)(void *view);        /* drawn as a CoreGroup: its opacity is the group's */
    bgsupp_get_fn get;
    bgsupp_set_fn set;
} hide_ops;

typedef struct {
    void *cls[HIDE_ELEMENTS];           /* NULL: class not found, the element is never touched */
    bg_view view[HIDE_ELEMENTS];
} hide_state;

static inline int hide_any(const hide_state *s) {
    for (int k = 0; k < HIDE_ELEMENTS; k++)
        if (s->view[k].s.suppressed) return 1;
    return 0;
}

/* UI thread, once per round. want: bit k hides HIDE[k]. With nothing wanted and nothing hidden the
 * OSD view is not walked at all. Only a view found in this round's walk is touched: one the UI took
 * out keeps what is to be restored until it is back. */
static inline void hide_tick(hide_state *s, const hide_ops *o, void *osd, unsigned want) {
    if (!osd || (!want && !hide_any(s))) return;
    void *found[HIDE_ELEMENTS] = { 0 };
    for (int i = 0, n = o->count(osd); i < n; i++) {
        void *v = o->at(osd, i);
        void *cls = v ? *(void **)v : NULL;
        for (int k = 0; k < HIDE_ELEMENTS; k++)
            if (s->cls[k] && cls == s->cls[k] && !found[k] && o->is_group(v)) found[k] = v;
    }
    for (int k = 0; k < HIDE_ELEMENTS; k++)
        bgview_tick(&s->view[k], (want >> k) & 1, found[k], o->get, o->set);
}

#endif
